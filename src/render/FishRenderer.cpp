#include "render/ItemContact.h"
#include "render/FishRenderer.h"
#include "render/GoblinRenderer.h"
#include "raymath.h"
#include <fstream>
#include <stdexcept>

namespace wilds {
namespace {
template<class T> void read(std::istream& in,T& value){
    if(!in.read(reinterpret_cast<char*>(&value),sizeof(value)))throw std::runtime_error("Incomplete fish rig");
}
void surface(Shader shader,int state){
    for(const char* uniform:{"tileAtlas","worldSurface"})SetShaderValue(shader,GetShaderLocation(shader,uniform),&state,SHADER_UNIFORM_INT);
}
}

void FishRenderer::Load(){
    const std::filesystem::path folder="assets/models/mobs/fish";
    skin_=LoadMaterialDefault();
    egg_=GenMeshSphere(.024f,4,5);
    for(size_t i=0;i<species_.size();++i){
        auto& kind=species_[i];
        std::string name=FishKinds[i].asset;
        kind.colors.resize(FishKinds[i].skins);
        std::ifstream in(folder/(name+".rig"),std::ios::binary);
        char signature[4];unsigned count;
        read(in,signature);read(in,count);
        if(std::string_view(signature,4)!="AFS2"||!count||count>32)throw std::runtime_error("Invalid fish rig");
        for(unsigned j=0;j<count;++j){
            auto& bone=kind.bones.emplace_back();
            unsigned hasMesh;
            read(in,bone.parent);read(in,bone.spine);read(in,bone.pivot);read(in,bone.hinge);read(in,hasMesh);
            if(bone.parent < -1||bone.parent>=int(j)||bone.spine < -1||bone.spine>5||hasMesh>1)
                throw std::runtime_error("Invalid fish hierarchy");
            if(hasMesh)bone.mesh=LoadCreatureMesh(in);
            read(in,bone.motion);
        }
        for(int v=0;v<int(kind.colors.size());++v){
            auto& texture=kind.colors[v];
            texture=LoadTexture((folder/(name+"_"+std::to_string(v)+".png")).string().c_str());
            if(texture.width!=128||texture.height!=128)throw std::runtime_error("Expected 128px fish skin");
            SetTextureFilter(texture,TEXTURE_FILTER_POINT);
        }
    }
}
void FishRenderer::Release(){
    for(auto& species:species_){
        for(auto& bone:species.bones)if(bone.mesh.vertexCount)UnloadMesh(bone.mesh);
        for(auto texture:species.colors)if(texture.id)UnloadTexture(texture);
        species={};
    }
    if(egg_.vertexCount)UnloadMesh(egg_);
    if(skin_.maps)MemFree(skin_.maps);
    egg_={};skin_={};
}
std::array<Matrix,32> FishRenderer::Pose(const Fish& f) const{
    const auto& species=species_[f.species];
    float frame=f.phase*(Frames/(2*PI));
    int a=int(frame)%Frames,b=(a+1)%Frames;
    float t=frame-std::floor(frame),scale=f.Growth();
    Matrix orientation=MatrixMultiply(MatrixRotateX(f.pitch),MatrixRotateY(-f.yaw));
    Matrix base=MatrixMultiply(MatrixMultiply(MatrixScale(scale,scale,scale),orientation),MatrixTranslate(f.x,f.y,f.z));
    std::array<Matrix,32> transforms;
    for(size_t i=0;i<species.bones.size();++i){
        const auto& joint=species.bones[i];
        auto sample=[&](int clip){return Vector3Lerp(joint.motion[clip][a],joint.motion[clip][b],t);};
        Vector3 angles=Vector3Lerp(Vector3Lerp(sample(0),sample(1),f.escapeBlend),sample(2),f.landBlend);
        if(joint.spine>0){
            angles.x-=std::remainder(f.heading[joint.spine]-f.heading[joint.spine-1],2*PI);
            angles.x=std::clamp(angles.x,-.57f,.57f);
        }
        auto p=joint.pivot;
        Matrix rotation=MatrixMultiply(MatrixRotateZ(angles.y),MatrixRotateY(angles.x));
        if(joint.spine>0)rotation=MatrixMultiply(rotation,MatrixRotateX(f.elevation[joint.spine]-f.elevation[joint.spine-1]));
        if(angles.z!=0)rotation=MatrixMultiply(rotation,MatrixRotate(joint.hinge,angles.z));
        Matrix local=MatrixMultiply(MatrixMultiply(MatrixTranslate(-p.x,-p.y,-p.z),rotation),MatrixTranslate(p.x,p.y,p.z));
        transforms[i]=MatrixMultiply(local,joint.parent<0?base:transforms[joint.parent]);
    }
    return transforms;
}
bool FishRenderer::Touches(const Fish& fish,const ItemContact& item) const{
    const auto pose=Pose(fish);const auto& bones=species_[fish.species].bones;
    for(size_t i=0;i<bones.size();++i)if(item.Touches(bones[i].mesh,pose[i]))return true;
    return false;
}
void FishRenderer::Draw(const Fish& f,Material terrain) const{
    const auto& species=species_[f.species];auto transforms=Pose(f);
    Material mat=skin_;mat.shader=terrain.shader;
    mat.maps[MATERIAL_MAP_DIFFUSE].texture=species.colors[f.variant];
    mat.maps[MATERIAL_MAP_DIFFUSE].color=WHITE;
    surface(mat.shader,0);
    int cutout=1;SetShaderValue(mat.shader,GetShaderLocation(mat.shader,"playerCutout"),&cutout,SHADER_UNIFORM_INT);
    for(size_t i=0;i<species.bones.size();++i)
        if(species.bones[i].mesh.vertexCount)DrawMesh(species.bones[i].mesh,mat,transforms[i]);
    cutout=0;SetShaderValue(mat.shader,GetShaderLocation(mat.shader,"playerCutout"),&cutout,SHADER_UNIFORM_INT);
    surface(mat.shader,1);
}
void FishRenderer::DrawRoe(const FishRoe& r,Material terrain) const{
    // The cluster uses the normal scene lighting, including underwater shadows.
    auto mat=skin_;mat.shader=terrain.shader;
    auto& map=mat.maps[MATERIAL_MAP_DIFFUSE];auto previous=map;
    map.texture={};map.color={236,184,106,255};
    surface(mat.shader,0);
    for(int i=0;i<r.count;++i){
        float angle=i*2.4f;
        DrawMesh(egg_,mat,MatrixTranslate(r.x+.043f*std::cos(angle),r.y+.014f*(i%2),r.z+.043f*std::sin(angle)));
    }
    map=previous;surface(mat.shader,1);
}
}
