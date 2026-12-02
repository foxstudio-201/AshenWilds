#include "render/BlockLibrary.h"

#include "cgltf.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
Matrix NodeMatrix(const cgltf_node& node) {
    float a[16];
    cgltf_node_transform_world(&node,a);
    return {a[0],a[4],a[8],a[12], a[1],a[5],a[9],a[13],
            a[2],a[6],a[10],a[14], a[3],a[7],a[11],a[15]};
}

unsigned FaceFor(Vector3 n) {
    if (std::abs(n.x)>.999f) return n.x<0 ? West : East;
    if (std::abs(n.z)>.999f) return n.z<0 ? North : South;
    if (std::abs(n.y)>.999f) return n.y<0 ? Bottom : Top;
    return AllFaces;
}

Vector3 Turn(Vector3 v,int rotation) {
    switch(rotation) {
        case 1: return {v.z,v.y,-v.x};
        case 2: return {-v.x,v.y,-v.z};
        case 3: return {-v.z,v.y,v.x};
        default: return v;
    }
}

template<class T> T* MeshCopy(const std::vector<T>& values) {
    const auto bytes=static_cast<unsigned>(sizeof(T)*values.size());
    return static_cast<T*>(std::memcpy(MemAlloc(bytes),values.data(),bytes));
}
}

BlockLibrary::BlockLibrary(const fs::path& directory,const char* catalog) {
    if(std::string_view(catalog)=="catalog.txt")models_.emplace("leaf_block",Load(directory/"leaf_block.glb"));
    std::ifstream manifest(directory/catalog);
    for(std::string id; manifest>>id;) {
        if(id=="leaf_block")continue;
        if(!models_.emplace(id,Load(directory/(id+".glb"))).second)
            throw std::runtime_error("Duplicate block ID: "+id);
    }
    if(models_.empty()) throw std::runtime_error("Missing or empty block catalog: "+directory.string());
    TraceLog(LOG_INFO,"WORLD: loaded %d placeable block models",static_cast<int>(models_.size()));
}

const BlockModel& BlockLibrary::Get(const std::string& id) const {
    auto found=models_.find(id);
    if(found==models_.end()) throw std::runtime_error("Unknown block ID: "+id);
    return found->second;
}

int BlockLibrary::Material(const fs::path& albedo,Vector3 emission,bool foliage,float roughness) {
    const auto same=[&](const BlockMaterial& m){return m.roughness==roughness && m.albedo==albedo && m.foliage==foliage && Vector3Equals(m.emission,emission);};
    const auto found=std::find_if(materials_.begin(),materials_.end(),same);
    if(found!=materials_.end()) return static_cast<int>(found-materials_.begin());
    materials_.push_back({albedo,emission,foliage,roughness});
    return static_cast<int>(materials_.size())-1;
}

BlockModel BlockLibrary::Load(const fs::path& file) {
    const cgltf_options options{};
    cgltf_data* raw=nullptr;
    const std::string path=file.string();
    if(cgltf_parse_file(&options,path.c_str(),&raw)!=cgltf_result_success)
        throw std::runtime_error("Cannot open block model: "+path);
    const std::unique_ptr<cgltf_data,decltype(&cgltf_free)> gltf(raw,cgltf_free);
    if(cgltf_load_buffers(&options,raw,path.c_str())!=cgltf_result_success || cgltf_validate(raw)!=cgltf_result_success)
        throw std::runtime_error("Invalid glTF buffer or model: "+path);

    BlockModel result;
    const auto textureRoot=file.parent_path().parent_path().parent_path()/"textures/world/tiles";
    std::vector<Matrix> leafCells;
    for(size_t i=0;i<raw->nodes_count;++i)if(raw->nodes[i].name && std::strcmp(raw->nodes[i].name,"AshenLeafCell")==0)leafCells.push_back(NodeMatrix(raw->nodes[i]));
    int canopyMaterial=-1;
    // Packaged block files contain a single static scene with baked or node transforms.
    for(size_t n=0;n<raw->nodes_count;++n) {
        const auto& node=raw->nodes[n];
        if(!node.mesh) continue;
        const Matrix world=NodeMatrix(node);
        Matrix normalMatrix=MatrixTranspose(MatrixInvert(world));
        normalMatrix.m12=normalMatrix.m13=normalMatrix.m14=0;
        for(size_t p=0;p<node.mesh->primitives_count;++p) {
            const auto& prim=node.mesh->primitives[p];
            const auto* mat=prim.material;
            const auto* tex=mat ? mat->pbr_metallic_roughness.base_color_texture.texture : nullptr;
            if(prim.type!=cgltf_primitive_type_triangles || !tex || !tex->image || (!tex->image->uri && !tex->image->buffer_view))
                throw std::runtime_error("Expected textured triangles with a block tile: "+path);
            const float strength=mat->has_emissive_strength ? mat->emissive_strength.emissive_strength : 1.f;
            const Vector3 emission=Vector3Scale({mat->emissive_factor[0],mat->emissive_factor[1],mat->emissive_factor[2]},strength);
            const auto& image=*tex->image;
            const fs::path tile=image.uri?fs::path(image.uri).filename():fs::path(std::string(image.name?image.name:"")+".png");
            if(tile!=tile.filename()||tile.stem().empty()||tile.extension()!=".png")
                throw std::runtime_error("Expected a named world PNG tile: "+path);
            const int slot=Material(tile=="Cactus1_Texture.png"?textureRoot.parent_path()/"foliage/Plants"/tile:textureRoot/tile,emission,mat->double_sided && mat->alpha_mode==cgltf_alpha_mode_mask,mat->pbr_metallic_roughness.roughness_factor);
            if(!leafCells.empty() && materials_[slot].foliage){canopyMaterial=slot;continue;}
            const cgltf_accessor *positions=nullptr,*normals=nullptr,*uvs=nullptr;
            for(size_t a=0;a<prim.attributes_count;++a) {
                const auto& attr=prim.attributes[a];
                if(attr.type==cgltf_attribute_type_position) positions=attr.data;
                if(attr.type==cgltf_attribute_type_normal) normals=attr.data;
                if(attr.type==cgltf_attribute_type_texcoord && attr.index==0) uvs=attr.data;
            }
            if(!positions || !normals || !uvs) throw std::runtime_error("Missing position, normal or UV0: "+path);
            size_t count=prim.indices ? prim.indices->count : positions->count;
            for(size_t i=0;i<count;i+=3) {
                BlockTriangle tri{};
                tri.material=slot;
                for(size_t j=0;j<3;++j) {
                    size_t idx=prim.indices ? cgltf_accessor_read_index(prim.indices,i+j) : i+j;
                    float v[3],normal[3],uv[2];
                    if(!cgltf_accessor_read_float(positions,idx,v,3) || !cgltf_accessor_read_float(normals,idx,normal,3)
                       || !cgltf_accessor_read_float(uvs,idx,uv,2)) throw std::runtime_error("Unreadable block vertex: "+path);
                    tri.vertices[j]={Vector3Transform({v[0],v[1],v[2]},world),
                        Vector3Normalize(Vector3Transform({normal[0],normal[1],normal[2]},normalMatrix)), {uv[0],uv[1]}};
                }
                if(MatrixDeterminant(world)<0) std::swap(tri.vertices[1],tri.vertices[2]);
                tri.face=FaceFor(tri.vertices[0].normal);
                result.push_back(tri);
            }
        }
    }
    if(canopyMaterial>=0)for(auto transform:leafCells){
        Matrix normal=MatrixTranspose(MatrixInvert(transform));normal.m12=normal.m13=normal.m14=0;
        for(auto triangle:Get("leaf_block")){
            if(file.stem()=="pine")triangle.material=canopyMaterial;
            for(auto& vertex:triangle.vertices){vertex.position=Vector3Transform(vertex.position,transform);vertex.normal=Vector3Normalize(Vector3Transform(vertex.normal,normal));}
            result.push_back(triangle);
        }
    }
    if(result.empty()) throw std::runtime_error("Empty block geometry: "+path);
    return result;
}

void BlockMeshBuilder::Place(const BlockModel& block,Vector3 base,Vector3 scale,int turns,unsigned faces,Color tint,int fireIndex) {
    const Vector3 inverse{1.f/scale.x,1.f/scale.y,1.f/scale.z};
    const int rotation=(turns%4+4)%4;
    for(const auto& tri:block) {
        if(!(tri.face&faces)) continue;
        const Vector3 emission=library_.Materials()[tri.material].emission;
        auto& batch=batches_[{tri.material,Vector3LengthSqr(emission)>0 ? fireIndex : -1}];
        for(const auto& v:tri.vertices) {
            batch.positions.push_back(Vector3Add(base,Turn(Vector3Multiply(v.position,scale),rotation)));
            batch.normals.push_back(Turn(Vector3Normalize(Vector3Multiply(v.normal,inverse)),rotation));
            batch.uvs.push_back(v.uv);
            batch.colors.push_back(tint);
        }
    }
}

std::vector<WorldBatch> BlockMeshBuilder::Upload() const {
    std::vector<WorldBatch> world;
    int triangles=0;
    for(const auto& [key,geometry]:batches_) {
        Mesh mesh{};
        mesh.vertexCount=static_cast<int>(geometry.positions.size());
        mesh.triangleCount=mesh.vertexCount/3;
        mesh.vertices=reinterpret_cast<float*>(MeshCopy(geometry.positions));
        mesh.normals=reinterpret_cast<float*>(MeshCopy(geometry.normals));
        mesh.texcoords=reinterpret_cast<float*>(MeshCopy(geometry.uvs));
        mesh.colors=reinterpret_cast<unsigned char*>(MeshCopy(geometry.colors));
        UploadMesh(&mesh,false);
        world.push_back({LoadModelFromMesh(mesh),key.first,key.second});
        triangles+=mesh.triangleCount;
    }
    TraceLog(LOG_INFO,"WORLD: baked %d visible triangles in %d material batches",triangles,static_cast<int>(world.size()));
    return world;
}
