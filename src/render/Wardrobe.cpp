#include "render/Wardrobe.h"
#include "cgltf.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace {
unsigned char channel(float v) {return static_cast<unsigned char>(std::clamp(v,0.f,255.f));}
Color shade(Color c,float value) {return {channel(c.r*value),channel(c.g*value),channel(c.b*value),255};}
Color dye(Color src,Color target,Color reference) {
    return {channel(src.r*static_cast<float>(target.r)/reference.r),channel(src.g*static_cast<float>(target.g)/reference.g),
            channel(src.b*static_cast<float>(target.b)/reference.b),src.a};
}
// Find the smallest rearward translation that separates a rigid voxel and a
// posed body box. Testing the full volumes catches edge-to-face contacts
// between corners without inflating the shoulder or pushing across empty air.
float RearCellContact(Vector3 center,const std::array<Vector3,3>& axes,const BodyBox& box) {
    const auto offset=Vector3Subtract(Vector3Transform(center,box.inverse),box.center);
    Matrix linear=box.inverse;linear.m12=linear.m13=linear.m14=0;
    const Vector3 back{-linear.m8,-linear.m9,-linear.m10};
    const std::array<Vector3,3> edge{Vector3Transform(axes[0],linear),Vector3Transform(axes[1],linear),Vector3Transform(axes[2],linear)};
    const std::array<Vector3,3> basis{Vector3{1,0,0},Vector3{0,1,0},Vector3{0,0,1}};
    float escape=1e6f;
    auto overlaps=[&](Vector3 axis) {
        const float distance=Vector3DotProduct(offset,axis);
        const float radius=box.extent.x*std::abs(axis.x)+box.extent.y*std::abs(axis.y)+box.extent.z*std::abs(axis.z)
            +std::abs(Vector3DotProduct(edge[0],axis))+std::abs(Vector3DotProduct(edge[1],axis))+std::abs(Vector3DotProduct(edge[2],axis));
        if(std::abs(distance)>radius)return false;
        const float travel=Vector3DotProduct(back,axis);
        if(std::abs(travel)>1e-8f)escape=std::min(escape,(std::copysign(radius,travel)-distance)/travel);
        return true;
    };
    for(int i=0;i<3;++i)if(!overlaps(basis[i]))return 0;
    for(int i=0;i<3;++i) {
        if(!overlaps(Vector3CrossProduct(edge[i],edge[(i+1)%3])))return 0;
        for(auto axis:basis)if(!overlaps(Vector3CrossProduct(axis,edge[i])))return 0;
    }
    return escape+.0002f;
}

constexpr Vector3 earCenter{.221f,1.588f,0};
constexpr Vector3 earExtent{.026f,.055f,.044f};


}

void Wardrobe::Bind(Model& player) {
    const char* file="assets/models/wardrobe/wardrobe.glb";
    model_=LoadModel(file);
    cgltf_options opts{};cgltf_data* raw=nullptr;
    if(cgltf_parse_file(&opts,file,&raw)!=cgltf_result_success) throw std::runtime_error("Cannot read wardrobe attachments");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> owner(raw,cgltf_free);
    auto bone=[&](const std::string& name) {
        for(int i=0;i<player.boneCount;++i) if(name==player.bones[i].name) return i;
        return -1;
    };
    skin_.assign(player.boneCount,MatrixIdentity());
    shoulder_=bone("spine_02");
    const char* wornJoints[]={"head","spine_02","pelvis","foot.L","head","head","head","spine_02",
        "forearm.L","forearm.R","hand.L","hand.R","pelvis","shin.L","spine_02"};
    for(size_t i=0;i<wornBones_.size();++i)wornBones_[i]=bone(wornJoints[i]);
    wornPiece_=GenMeshCube(1,1,1);wornMaterial_=LoadMaterialDefault();
    const BoundingBox empty{{1e20f,1e20f,1e20f},{-1e20f,-1e20f,-1e20f}};
    bootBounds_.assign(OptionsFor(Part::Boots).styles.size(),{empty,empty});
    std::map<int,std::map<std::string,BoundingBox>> ties;
    int meshIndex=0;
    for(size_t n=0;n<raw->nodes_count;++n) {
        const auto& node=raw->nodes[n]; if(!node.mesh) continue;
        std::string label=node.name?node.name:"";
        auto a=label.find('|'),b=label.find('|',a+1),number=label.find_first_of("123456789");
        if(a==std::string::npos || b==std::string::npos || number>=a || node.mesh->primitives_count!=1 || meshIndex>=model_.meshCount)
            throw std::runtime_error("Invalid wardrobe mesh binding: "+label);
        const std::pair<const char*,Part> names[]={{"Hair",Part::Hair},{"Ear",Part::Ears},{"Shirt",Part::Shirt},{"Trousers",Part::Trousers},
            {"Boots",Part::Boots},{"Glasses",Part::Glasses},{"Cape",Part::Cape}};
        auto it=std::find_if(std::begin(names),std::end(names),[&](const auto& e){return label.substr(0,number)==e.first;});
        if(it==std::end(names)) throw std::runtime_error("Unknown wardrobe group: "+label);
        if(it->second!=Part::Cape){++meshIndex;continue;}
        auto attachment=label.substr(a+1,b-a-1);
        const int joint=bone(attachment=="pelvis" && bone("hips_lower")>=0?"hips_lower":attachment);
        if(joint<0) throw std::runtime_error("Wardrobe joint is missing: "+label);
        int style=std::stoi(label.substr(number,a-number))-(it->second==Part::Ears?1:0);
        if(it->second==Part::Boots&&size_t(style)<bootBounds_.size()&&(attachment.starts_with("foot.")||attachment.starts_with("ball."))){
            const auto box=GetMeshBoundingBox(model_.meshes[meshIndex]);
            auto& bounds=bootBounds_[style][attachment.ends_with(".R")?1:0];
            bounds.min=Vector3Min(bounds.min,box.min);bounds.max=Vector3Max(bounds.max,box.max);
        }
        auto d=label.find('|',b+1);
        const auto section=d==std::string::npos?std::string("fringe"):label.substr(d+1);
        const bool sharedHair=it->second==Part::Hair && section=="lining";
        pieces_.push_back({it->second,style,joint,meshIndex,label.substr(b+1,d==std::string::npos?d:d-b-1),sharedHair});
        if(it->second==Part::Hair && section!="lining") {
            if(section.starts_with("band"))ties[style][section.substr(4)]=GetMeshBoundingBox(model_.meshes[meshIndex]);
            auto& grid=hairGrids_.emplace_back();
            grid.style=style;grid.mesh=meshIndex;grid.section=section;
            grid.band=section.starts_with("band");grid.bun=section=="bun";
        }
        ++meshIndex;
    }
    // Evaluate the cap before any bands or tails, also for Blender exports in
    // which the node ordering differs from the generated wardrobe.
    std::stable_partition(hairGrids_.begin(),hairGrids_.end(),[](const HairGrid& g){return g.section=="fringe";});
    std::map<int,int> caps;
    for(size_t i=0;i<hairGrids_.size();++i) {
        auto& grid=hairGrids_[i];auto& mesh=model_.meshes[grid.mesh];
        if(grid.section=="fringe") {
            caps[grid.style]=int(i);
            grid.rootY=GetMeshBoundingBox(mesh).max.y;
        } else {
            grid.parent=caps.at(grid.style);
            auto dot=grid.section.find('.');
            const auto& band=ties.at(grid.style).at(dot==std::string::npos?"":grid.section.substr(dot));
            grid.attachment=Vector3Scale(Vector3Add(band.min,band.max),.5f);
            grid.rootY=grid.bun?band.max.y:band.min.y;
        }
        grid.Bind(mesh);
    }
    inverseTurn_=MatrixIdentity();
    auto box=[&](const std::string& joint,Vector3 center,Vector3 extent,bool upper=false){
        colliders_.push_back({bone(joint),center,extent,upper});
    };
    box("head",{0,1.618f,0},{.218f,.221f,.169f},true);
    box("neck",{0,1.39f,0},{.093f,.064f,.085f},true);
    box("spine_02",{0,1.249f,0},{.216f,.132f,.142f},true);
    box("spine_01",{0,1.062f,0},{.185f,.127f,.132f},true);
    box(bone("hips_lower")>=0?"hips_lower":"pelvis",{0,.90f,0},{.18f,.089f,.125f});
    for(int sign:{-1,1}) {
        const char* side=sign<0?".R":".L";
        box("head",{sign*earCenter.x,earCenter.y,earCenter.z},earExtent,true);
        box(std::string("upperarm")+side,{sign*.257f,1.205f,0},{.074f,.134f,.087f},true);
        box(std::string("forearm")+side,{sign*.257f,.97f,0},{.061f,.126f,.076f},true);
        box(std::string("hand")+side,{sign*.257f,.814f,0},{.045f,.075f,.068f},true);
        box(std::string("thigh")+side,{sign*.10f,.705f,0},{.107f,.231f,.127f});
        box(std::string("shin")+side,{sign*.11f,.305f,0},{.1f,.22f,.111f});
        box(std::string("foot")+side,{sign*.11f,.068f,.048f},{.095f,.078f,.146f});
    }
    std::vector<BoundingBox> bounds(player.boneCount,empty);
    for(int m=0;m<player.meshCount;++m){
        const Mesh& mesh=player.meshes[m];
        auto tex=player.materials[player.meshMaterial[m]].maps[MATERIAL_MAP_ALBEDO].texture;
        const bool legacyAtlas=tex.width==256&&tex.height==128;
        if(!mesh.boneIds||!mesh.texcoords||(!legacyAtlas&&(tex.width!=512||tex.height!=512)))continue;
        for(int i=0;i<mesh.vertexCount;++i){
            int tile=int(mesh.texcoords[i*2]*8)+8*int(mesh.texcoords[i*2+1]*4);
            if(legacyAtlas&&(tile==4||tile==5))continue;
            int j=mesh.boneIds[i*4];
            Vector3 v{mesh.vertices[i*3],mesh.vertices[i*3+1],mesh.vertices[i*3+2]};
            bounds[j].min=Vector3Min(bounds[j].min,v);
            bounds[j].max=Vector3Max(bounds[j].max,v);
        }
    }
    fit_.assign(player.boneCount,MatrixIdentity());
    auto fit=[&](const std::string& name,Vector3 center,Vector3 half){
        int joint=bone(name);
        if(joint<0||bounds[joint].min.x>bounds[joint].max.x)return;
        auto box=bounds[joint];
        if(name=="spine_02")for(const char* breast:{"breast.L","breast.R"}){
            int j=bone(breast);
            if(j>=0&&bounds[j].min.x<=bounds[j].max.x)box.max.z=std::max(box.max.z,bounds[j].max.z);
        }
        auto target=Vector3Scale(Vector3Add(box.min,box.max),.5f);
        auto factor=Vector3Divide(Vector3Scale(Vector3Subtract(box.max,box.min),.5f),half);
        auto resize=MatrixScale(factor.x,factor.y,factor.z);
        fit_[joint]=MatrixMultiply(MatrixMultiply(MatrixTranslate(-center.x,-center.y,-center.z),resize),
                                   MatrixTranslate(target.x,target.y,target.z));
    };
    const Vector3 crownCenter{0,1.618f,0};
    fit("head",crownCenter,{.212f,.218f,.165f});
    // Hair is tiled in square cells. Match the head width and centre uniformly.
    const auto& headFit=fit_[bone("head")];
    auto targetCenter=Vector3Transform(crownCenter,headFit);
    const float hairScale=headFit.m0;
    auto offset=Vector3Subtract(targetCenter,Vector3Scale(crownCenter,hairScale));
    hairFit_=MatrixMultiply(MatrixScale(hairScale,hairScale,hairScale),MatrixTranslate(offset.x,offset.y,offset.z));
    fit("neck",{0,1.39f,0},{.085f,.06f,.08f});
    fit("spine_02",{0,1.25f,-.001f},{.20f,.12f,.115f});
    fit("spine_01",{0,1.06f,0},{.165f,.125f,.105f});
    fit("hips_lower",{0,.9035f,.0073f},{.17f,.0835f,.1163f});
    if(bone("pelvis")>=0&&bone("hips_lower")>=0)fit_[bone("pelvis")]=fit_[bone("hips_lower")];
    for(int side:{-1,1}){
        std::string suffix=side<0?".R":".L";
        fit("upperarm"+suffix,{side*.257f,1.204f,0},{.0575f,.124f,.07f});
        fit("forearm"+suffix,{side*.257f,.97f,0},{.049f,.115f,.06f});
        fit("hand"+suffix,{side*.257f,.807f,0},{.043f,.061f,.061f});
        fit("thigh"+suffix,{side*.1f,.6697f,0},{.09f,.2147f,.10f});
        fit("shin"+suffix,{side*.11f,.272f,0},{.0685f,.189f,.0765f});
        fit("foot"+suffix,{side*.11f,.07f,.03f},{.0857f,.065f,.1148f});
        if(bone("ball"+suffix)>=0&&bone("foot"+suffix)>=0)fit_[bone("ball"+suffix)]=fit_[bone("foot"+suffix)];
    }
    const auto& headBounds=bounds[wornBones_[0]];
    const auto canonicalHead=MatrixInvert(hairFit_);
    scalp_={Vector3Transform(headBounds.min,canonicalHead),Vector3Transform(headBounds.max,canonicalHead)};
    // Use the actual skinned surfaces for hair. The cloak has a looser clothing envelope.
    for(const auto& c:colliders_) {
        if(c.bone<0 || c.bone==wornBones_[0] || c.center.y<.85f)continue;
        const auto& actual=bounds[c.bone];
        if(actual.min.x>actual.max.x)continue;
        auto undoFit=MatrixInvert(fit_[c.bone]);
        auto lo=Vector3Transform(actual.min,undoFit),hi=Vector3Transform(actual.max,undoFit);
        hairColliders_.push_back({c.bone,Vector3Scale(Vector3Add(lo,hi),.5f),Vector3Scale(Vector3Subtract(hi,lo),.5f),c.upper});
    }
    hairHeights_.resize(OptionsFor(Part::Hair).styles.size());
    for(const auto& piece:pieces_) if(piece.part==Part::Hair) {
        const float top=GetMeshBoundingBox(model_.meshes[piece.mesh]).max.y;
        for(int style=1;style<int(hairHeights_.size());++style)if(piece.Matches(style))
            hairHeights_[style]=std::max(hairHeights_[style],top-1.836f);
    }
    body_.reserve(colliders_.size());
    for(int m=0;m<player.meshCount;++m) {
        auto& part=player.meshes[m];
        auto tex=player.materials[player.meshMaterial[m]].maps[MATERIAL_MAP_ALBEDO].texture;
        if(tex.width==256 && tex.height==256 && part.texcoords) {
            faceTexture_=tex;
            sprites_.push_back({&part,{part.texcoords,part.texcoords+part.vertexCount*2}});
        }
        if(tex.width!=256 || tex.height!=128 || !part.texcoords) continue;
        skinTexture_=tex;
        for(int i=0;i<part.vertexCount;++i) {
            auto* p=part.vertices+3*i;
            int tile=static_cast<int>(part.texcoords[2*i]*8)+8*static_cast<int>(part.texcoords[2*i+1]*4);
            if(tile==5)
                features_.push_back({p,{p[0],p[1],p[2]},tile});
        }
    }
    if(!skinTexture_.id)return;
    SetTextureFilter(skinTexture_,TEXTURE_FILTER_POINT);
    atlas_=LoadImageFromTexture(skinTexture_);
    ImageFormat(&atlas_,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if(faceTexture_.id) {
        faceAtlas_=LoadImageFromTexture(faceTexture_);
        ImageFormat(&faceAtlas_,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetTextureFilter(faceTexture_,TEXTURE_FILTER_POINT);
    }
    TraceLog(LOG_INFO,"WARDROBE: bound %d modules and %d feature vertices",meshIndex,static_cast<int>(features_.size()));
}

void Wardrobe::Apply(Model& player,const Appearance& look) {
    if(!model_.meshCount) return;
    const bool bodyChanged=mouthFrame_<0||look_.parts!=look.parts||look_.female!=look.female;
    if(look_[Part::Hair].style!=look[Part::Hair].style)
        for(auto& grid:hairGrids_) grid.ready=false;
    look_=look;
    hairClearance_=hairHeights_[look[Part::Hair].style];
    print.Compose(look);
    cloak_.Configure(look[Part::Cape].style);
    if(!bodyChanged || !atlas_.data) return;
    int currentFrame=std::max(0,mouthFrame_);
    mouthFrame_=-1;
    SetMouthFrame(currentFrame);
    Color skin=look.ColorFor(Part::Face),iris=look.ColorFor(Part::Eyes),nose=look.ColorFor(Part::Nose);
    if(faceAtlas_.data) {
        auto face=ImageCopy(faceAtlas_);
        auto* pixels=static_cast<Color*>(face.data);
        for(int y=0;y<face.height;++y) for(int x=0;x<face.width;++x) {
            auto& c=pixels[y*face.width+x];
            if(!c.a) continue;
            const int row=y/32;
            if(c.r==239 && c.g==181 && c.b==136) c=skin;
            else if(row==5 && !(c.r==35 && c.g==9 && c.b==15)) c=dye(c,iris,{124,32,42,255});
            else if(row==4 || (row==6 && c.r<200)) {
                const auto& brows=look[Part::Brows];
                if(brows.dye!=0 || brows.rgb>=0)c=dye(c,look.ColorFor(Part::Brows),{190,144,140,255});
            } else if(row<3 && c.r<240 && (look[Part::Mouth].dye!=0 || look[Part::Mouth].rgb>=0))
                c=dye(c,look.ColorFor(Part::Mouth),{147,79,74,255});
            else if(row==7 && look[Part::Shirt].style) c=dye(c,look.ColorFor(Part::Shirt),{88,104,117,255});
        }
        ImageFormat(&face,faceTexture_.format);
        UpdateTexture(faceTexture_,face.data);
        UnloadImage(face);
    }
    auto image=ImageCopy(atlas_);
    auto* pixels=static_cast<Color*>(image.data);
    for(int y=0;y<128;++y) for(int x=0;x<256;++x) {
        int tile=x/32+8*(y/32),u=x%32,v=y%32;
        auto& c=pixels[y*256+x];
        if(tile<20 && tile!=6 && tile!=7) c=dye(c,tile==5?nose:skin,{239,203,191,255});
        if(tile==28) c=dye(c,iris,{59,152,159,255});
        if(tile>=20 && tile<=23) c=dye(c,look.ColorFor(Part::Trousers),{102,121,138,255});
        if(tile==6 && look[Part::Hair].style) c=shade(look.ColorFor(Part::Hair),.78f+(c.r-100)*.004f);
        if(tile==1 && v>=19 && v<27) {
            int side=std::min(u,31-u),style=look[Part::Face].style;
            if(style==1 && side>=4 && side<=10 && (u*7+v*11)%19<2) c=shade(c,.67f);
            if(style==2 && side>=3 && side<=9 && (v==20+side/3 || v==23+side/3)) c={75,111,110,255};
            if(style==3 && u>=21 && u<=28 && (v==u-1 || v==u-2)) c=shade(c,.70f);
        }
    }
    ImageFormat(&image,skinTexture_.format);
    UpdateTexture(skinTexture_,image.data);UnloadImage(image);
    for(int m=0;m<player.materialCount;++m) {
        auto& tex=player.materials[m].maps[MATERIAL_MAP_ALBEDO].texture;
        if(tex.id==skinTexture_.id && tex.mipmaps>1) {GenTextureMipmaps(&tex);break;}
    }
    int head=wornBones_[0];
    Matrix fit=head>=0?fit_[head]:MatrixIdentity(), unfit=MatrixInvert(fit);
    for(const auto& f:features_) {
        Vector3 p=Vector3Transform(f.original,unfit);
        if(f.tile==5) {
            int s=look[Part::Nose].style;
            p.x*=s==1?1.22f:s==2?.85f:1.f;
            p.y=1.577f+(p.y-1.577f)*(s==1?.72f:s==2?1.28f:1.f);
            p.z=.15f+(p.z-.15f)*(s==2?1.40f:1.f);
        }
        p=Vector3Transform(p,fit);
        f.xyz[0]=p.x;f.xyz[1]=p.y;f.xyz[2]=p.z;
    }
}
void Wardrobe::SetMouthFrame(int frame) {
    if(frame==mouthFrame_) return;
    mouthFrame_=frame;
    for(auto& sprite:sprites_) {
        auto& mesh=*sprite.mesh;
        for(int i=0;i<mesh.vertexCount;++i) {
            float u=sprite.original[2*i], v=sprite.original[2*i+1];
            int row=int(v*8);
            if(row==0) {u+=look_[Part::Mouth].style/8.f;v+=frame/8.f;}
            if(row==4) u+=look_[Part::Brows].style/8.f;
            if(row==3 || row==5 || row==6) u+=look_[Part::Eyes].style/8.f;
            mesh.texcoords[2*i]=u;mesh.texcoords[2*i+1]=v;
        }
        UpdateMeshBuffer(mesh,1,mesh.texcoords,mesh.vertexCount*2*sizeof(float),0);
    }
}
void Wardrobe::HairGrid::Bind(Mesh& source) {
    using Key=std::array<int,3>;
    const auto origin=GetMeshBoundingBox(source).min;
    const auto* positions=reinterpret_cast<const Vector3*>(source.vertices);
    const auto* sourceNormals=reinterpret_cast<const Vector3*>(source.normals);
    const auto* sourceUV=reinterpret_cast<const Vector2*>(source.texcoords);
    const auto vertex=[&](int i){return source.indices?source.indices[i]:i;};
    Vector3 span=Vector3Subtract(Vector3Max(positions[vertex(0)],Vector3Max(positions[vertex(1)],positions[vertex(2)])),
                                 Vector3Min(positions[vertex(0)],Vector3Min(positions[vertex(1)],positions[vertex(2)])));
    edge=std::max({span.x,span.y,span.z});
    if(edge<.001f)throw std::runtime_error("Empty voxel face in hair mesh");
    auto key=[&](Vector3 p) {
        p=Vector3Scale(Vector3Subtract(p,origin),1/edge);
        return Key{int(std::lround(p.x)),int(std::lround(p.y)),int(std::lround(p.z))};
    };
    std::map<Key,int> occupied;
    std::map<std::pair<int,Key>,int> unique;
    std::vector<Key> neighbours;
    std::vector<Vector2> uv;
    std::vector<Vector3> normal;
    int lastRow=0;
    for(int i=0;i<source.triangleCount*3;i+=3) {
        const Vector3 a=positions[vertex(i)],b=positions[vertex(i+1)],c=positions[vertex(i+2)];
        const auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b,a),Vector3Subtract(c,a)));
        const auto face=Vector3Scale(Vector3Add(Vector3Min(a,Vector3Min(b,c)),Vector3Max(a,Vector3Max(b,c))),.5f);
        const auto center=Vector3Subtract(face,Vector3Scale(n,.5f*edge));
        const Vector3 half{edge*.5f,edge*.5f,edge*.5f};
        const auto id=key(Vector3Subtract(center,half));
        auto [it,newCell]=occupied.emplace(id,int(cells.size()));
        if(newCell) {
            int row=std::max(0,int(std::floor(std::abs(center.y-rootY)/edge)));
            cells.push_back({center,center,{0,0,0,1},row});
            lastRow=std::max(lastRow,row);
        }
        neighbours.push_back({id[0]+int(std::lround(n.x)),id[1]+int(std::lround(n.y)),id[2]+int(std::lround(n.z))});
        for(int v=i;v<i+3;++v) {
            const auto p=positions[vertex(v)];
            auto [corner,added]=unique.emplace(std::pair{it->second,key(p)},int(corners.size()));
            if(added)corners.push_back({p,p,it->second});
            indices.push_back(corner->second);uv.push_back(sourceUV[vertex(v)]);normal.push_back(sourceNormals[vertex(v)]);
        }
    }
    surfaceVertices=int(indices.size());
    for(auto& chain:chains)chain.resize(lastRow+2);
    contacts.resize(lastRow+1);
    mount=MatrixIdentity();
    // Link the outer edges of neighbouring cubes. The strip has zero area
    // at rest and closes the hinge when two rigid layers rotate apart.
    std::map<std::pair<Key,Key>,std::pair<int,int>> edges;
    auto copyCorner=[&](int v) {
        indices.push_back(indices[v]);
        const auto tex=uv[v];const auto n=normal[v];
        uv.push_back(tex);normal.push_back(n);
    };
    for(int i=0;i<surfaceVertices;i+=3) {
        if(occupied.contains(neighbours[i/3]))continue;
        for(int j=0;j<3;++j) {
            int a=i+j,b=i+(j+1)%3;
            auto ka=key(corners[indices[a]].rest),kb=key(corners[indices[b]].rest);
            auto [it,first]=edges.emplace(std::minmax(ka,kb),std::pair{a,b});
            if(first)continue;
            auto [u,v]=it->second;
            if(corners[indices[a]].cell!=corners[indices[u]].cell) {
                if(ka!=key(corners[indices[v]].rest))std::swap(u,v);
                for(int index:{b,a,v,b,v,u})copyCorner(index);
            }
            edges.erase(it);
        }
    }
    Mesh expanded{};
    expanded.vertexCount=int(indices.size());expanded.triangleCount=expanded.vertexCount/3;
    const auto n=indices.size();
    expanded.vertices=static_cast<float*>(MemAlloc(unsigned(n*sizeof(Vector3))));
    expanded.normals=static_cast<float*>(MemAlloc(unsigned(n*sizeof(Vector3))));
    expanded.texcoords=static_cast<float*>(MemAlloc(unsigned(n*sizeof(Vector2))));
    for(size_t i=0;i<n;++i)reinterpret_cast<Vector3*>(expanded.vertices)[i]=corners[indices[i]].rest;
    std::copy(normal.begin(),normal.end(),reinterpret_cast<Vector3*>(expanded.normals));
    std::copy(uv.begin(),uv.end(),reinterpret_cast<Vector2*>(expanded.texcoords));
    UploadMesh(&expanded,true);
    UnloadMesh(source);source=expanded;
}

void Wardrobe::HairGrid::Sample(Vector3 p,Vector3& shift,Quaternion& rotation) const {
    const float depth=std::max(0.f,(rootY-p.y)*(bun?-1.f:1.f)/edge);
    const int row=std::min(int(chains[0].size())-2,int(depth));
    const float fraction=std::clamp(depth-row,0.f,1.f);
    const float u=std::clamp(.5f+p.x/.424f,0.f,1.f);
    // Rear and temple rows above the nape must not inherit bang motion.
    const float v=std::clamp(p.z/(edge*2.f),0.f,1.f);
    Vector3 tangent{},start{};
    for(int i=0;i<(parent<0?4:1);++i) {
        const float weight=parent<0?((i&1)?u:1-u)*((i&2)?v:1-v):1.f;
        const auto& link=chains[i][row];
        tangent=Vector3Add(tangent,Vector3Scale(link.tangent,weight));
        start=Vector3Add(start,Vector3Scale(link.shift,weight));
    }
    const Vector3 vertical{0,bun?1.f:-1.f,0};
    const auto dir=Vector3Normalize(Vector3Add(vertical,tangent));
    shift=Vector3Add(start,Vector3Scale(Vector3Subtract(dir,vertical),fraction*edge));
    rotation=QuaternionFromVector3ToVector3(vertical,dir);
}

float Wardrobe::HairGrid::ContactOffset(int row,float z) const {
    if(parent<0 && z<=0 && rootY-(float(row)+.5f)*edge>=napeY)return 0;
    const float distance=std::min(contacts[row][z>0],.70f*edge*row);
    return std::copysign(distance,z);
}

Matrix Wardrobe::HairGrid::AttachmentAt(Vector3 p) const {
    Vector3 shift{};Quaternion q{};
    Sample(p,shift,q);
    const int row=std::clamp(int((rootY-p.y)/edge),0,int(contacts.size())-1);
    shift.z+=ContactOffset(row,p.z);
    return MatrixMultiply(MatrixMultiply(MatrixTranslate(-p.x,-p.y,-p.z),QuaternionToMatrix(q)),
                          MatrixTranslate(p.x+shift.x,p.y+shift.y,p.z+shift.z));
}

void Wardrobe::HairGrid::Pose(float dt,Matrix frame,Vector3 wind,const BoundingBox& scalp,const std::vector<BodyBox>& body) {
    napeY=scalp.min.y+edge;  // The last row at the rear hairline stays on the skull.
    const Vector3 vertical{0,bun?1.f:-1.f,0};
    const auto local=MatrixMultiply(mount,frame),inverse=MatrixInvert(local);
    const float elapsed=std::clamp(dt,0.f,.08f);
    const int steps=std::max(1,int(std::ceil(elapsed*120)));
    const float step=elapsed/steps;
    Matrix axes=inverse;axes.m12=axes.m13=axes.m14=0;
    const auto air=Vector3Transform(wind,axes);
    if(!band)for(int i=0;i<(parent<0?4:1);++i) {
        const Vector3 root=parent<0?Vector3{(i&1)?.212f:-.212f,rootY,(i&2)?.215f:-.215f}:attachment;
        const auto worldRoot=Vector3Transform(root,local);
        auto& chain=chains[i];
        if(!ready)std::fill(chain.begin(),chain.end(),Link{});
        auto inertia=ready && elapsed>0?Vector3Scale(Vector3Transform(Vector3Subtract(previousRoots[i],worldRoot),axes),.11f/elapsed):Vector3{};
        previousRoots[i]=worldRoot;
        inertia=Vector3ClampValue(inertia,0,.32f);
        Vector3 target=Vector3Add(Vector3Scale(air,bun?.016f:.079f),inertia);
        if(parent<0 && root.z>0 && target.z<0) {
            target.x+=std::copysign(-target.z*.18f,root.x);
        }
        target.y=0;target=Vector3ClampValue(target,0,bun?.25f:.78f);
        for(int sub=0;sub<steps;++sub) {
            Vector3 upstream{};
            for(size_t r=0;r+1<chain.size();++r) {
                auto& link=chain[r];
                // Each voxel row follows the previous row with its own response
                // time. The first voxel cap is fixed at the crown or carried tie.
                const bool pinned=r==0 || (parent<0 && !(i&2) && rootY-(float(r)+.5f)*edge>=napeY);
                const auto goal=pinned?Vector3{}:Vector3Lerp(upstream,target,.21f);
                const auto dir=Vector3Normalize(Vector3Add(vertical,goal));
                const auto slope=Vector3Subtract(dir,vertical);
                const auto previous=link.direction;
                const float stiffness=bun?1550.f:1050.f;
                const float damping=bun?66.f:51.f;
                auto acceleration=Vector3Subtract(Vector3Scale(Vector3Subtract(slope,previous),stiffness),
                                                  Vector3Scale(link.velocity,damping));
                link.velocity=Vector3Add(link.velocity,Vector3Scale(acceleration,step));
                link.direction=Vector3Add(previous,Vector3Scale(link.velocity,step));
                upstream={previous.x/std::max(.40f,std::abs(vertical.y+previous.y)),0,
                          previous.z/std::max(.40f,std::abs(vertical.y+previous.y))};
            }
        }
        Vector3 shift{};
        for(size_t r=0;r+1<chain.size();++r) {
            auto& link=chain[r];link.shift=shift;
            auto dir=Vector3Normalize(Vector3Add(vertical,link.direction));
            if(parent<0 && (i&2) && dir.z<0) {
                // Slide along the forehead, then bend back from the jaw.
                // Accumulate corrected segment directions, so that the length
                // used against the head is not released all at once at the chin.
                const auto start=Vector3Add(root,Vector3Add(Vector3Scale(vertical,edge*float(r)),shift));
                if(start.y>=scalp.min.y && start.y+dir.y*edge<=scalp.max.y+.5f*edge) {
                    const float clearance=std::max(0.f,start.z-std::min(root.z,scalp.max.z));
                    dir.z=std::max(dir.z,-clearance/edge);
                    dir.y=-std::sqrt(std::max(0.f,1-dir.x*dir.x-dir.z*dir.z));
                }
            }
            link.tangent=Vector3Subtract(dir,vertical);
            shift=Vector3Add(shift,Vector3Scale(link.tangent,edge));
        }
    }
    ready=true;
    const auto mountRotation=QuaternionFromMatrix(mount);
    for(auto& cell:cells) {
        Vector3 displacement{};Quaternion q=QuaternionIdentity();
        if(!band)Sample(cell.rest,displacement,q);
        cell.posed=Vector3Transform(Vector3Add(cell.rest,displacement),mount);
        cell.rotation=QuaternionMultiply(mountRotation,q);
    }
    for(auto& row:contacts)row={};
    // Bangs can sweep freely through the torso below the chin. On the head,
    // arrest only the inward component, and retain the original fit at rest.
    for(const auto& cell:cells) {
        if(parent>=0 || cell.row==0 || cell.rest.z<=0)continue;
        const auto m=QuaternionToMatrix(cell.rotation);
        const Vector3 half{.5f*edge*(std::abs(m.m0)+std::abs(m.m4)+std::abs(m.m8)),
                           .5f*edge*(std::abs(m.m1)+std::abs(m.m5)+std::abs(m.m9)),
                           .5f*edge*(std::abs(m.m2)+std::abs(m.m6)+std::abs(m.m10))};
        if(cell.posed.y+half.y<=scalp.min.y || cell.posed.y-half.y>=scalp.max.y ||
           cell.posed.x+half.x<=scalp.min.x || cell.posed.x-half.x>=scalp.max.x)continue;
        const float front=std::min(cell.rest.z-.5f*edge,scalp.max.z+.0005f);
        contacts[cell.row][1]=std::max(contacts[cell.row][1],front-cell.posed.z+half.z);
    }
    for(const auto& cell:cells) {
        if(band || cell.row==0 || cell.rest.z>0 || (parent<0 && cell.rest.y>=napeY) || cell.posed.y>scalp.min.y+.06f)continue;
        const auto m=QuaternionToMatrix(cell.rotation);
        const std::array<Vector3,3> cellAxes{Vector3Scale({m.m0,m.m1,m.m2},.5f*edge),
                                         Vector3Scale({m.m4,m.m5,m.m6},.5f*edge),
                                         Vector3Scale({m.m8,m.m9,m.m10},.5f*edge)};
        for(const auto& box:body)contacts[cell.row][0]=std::max(contacts[cell.row][0],RearCellContact(cell.posed,cellAxes,box));
    }
    for(int side=0;side<2;++side) {
        for(size_t r=1;r<contacts.size();++r)
            contacts[r][side]=std::max(contacts[r][side],contacts[r-1][side]-.37f*edge);
        for(size_t r=contacts.size();r>2;--r)
            contacts[r-2][side]=std::max(contacts[r-2][side],contacts[r-1][side]-.37f*edge);
    }
    for(auto& corner:corners) {
        const auto& cell=cells[corner.cell];
        corner.posed=Vector3Add(cell.posed,Vector3RotateByQuaternion(Vector3Subtract(corner.rest,cell.rest),cell.rotation));
        corner.posed.z+=ContactOffset(cell.row,cell.rest.z);
    }
}

void Wardrobe::UpdateHair(float dt,Matrix turn,Vector3 wind) {
    const Matrix frame=MatrixMultiply(hairFrame_,turn);
    hairBody_.clear();
    for(const auto& collider:hairColliders_) {
        const auto boxFrame=MatrixMultiply(skin_[collider.bone],turn);
        hairBody_.push_back({collider.center,collider.extent,{},MatrixMultiply(frame,MatrixInvert(boxFrame)),
                             collider.bone==shoulder_});
    }
    for(auto& grid:hairGrids_) {
        if(grid.style!=look_[Part::Hair].style){grid.ready=false;continue;}
        if(grid.parent>=0)grid.mount=hairGrids_[grid.parent].AttachmentAt(grid.attachment);
        grid.Pose(dt,frame,wind,scalp_,hairBody_);
        const Mesh& mesh=model_.meshes[grid.mesh];
        deformed_.resize(mesh.vertexCount);normals_.resize(mesh.vertexCount);
        const auto* restNormals=reinterpret_cast<const Vector3*>(mesh.normals);
        for(int i=0;i<mesh.vertexCount;++i) {
            const auto& corner=grid.corners[grid.indices[i]];
            deformed_[i]=corner.posed;
            if(i<grid.surfaceVertices)normals_[i]=Vector3RotateByQuaternion(restNormals[i],grid.cells[corner.cell].rotation);
        }
        for(int i=grid.surfaceVertices;i<mesh.vertexCount;i+=3) {
            const auto normal=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(deformed_[i+1],deformed_[i]),
                                                                    Vector3Subtract(deformed_[i+2],deformed_[i])));
            normals_[i]=normals_[i+1]=normals_[i+2]=normal;
        }
        const int bytes=mesh.vertexCount*sizeof(Vector3);
        UpdateMeshBuffer(mesh,0,deformed_.data(),bytes,0);UpdateMeshBuffer(mesh,2,normals_.data(),bytes,0);
    }
}

Vector2 Wardrobe::SoleSize(int side,Vector2 bare) const{
    const auto style=look_[Part::Boots].style;
    if(style<=0||size_t(style)>=bootBounds_.size())return bare;
    const auto& bounds=bootBounds_[style][side];
    if(bounds.min.x>bounds.max.x)return bare;
    return {bounds.max.x-bounds.min.x,bounds.max.z-bounds.min.z};
}
void Wardrobe::Update(const std::vector<Matrix>& skin,float dt,float time,const std::string& clip,float floor,float yaw) {
    if(!model_.meshCount || skin.empty()) return;
    for(size_t i=0;i<skin.size();++i)skin_[i]=MatrixMultiply(fit_[i],skin[i]);

    hairFrame_=MatrixMultiply(hairFit_,skin[wornBones_[0]]);
    float speed=clip.starts_with("Run") ? 10.f : clip.starts_with("Walk") ? 4.f : clip.starts_with("Fly") ? 7.f : 0.f;
    Vector3 wind{0,0,clip.ends_with("Backward") ? speed*.6f : -speed};
    const auto turn=MatrixRotateY(yaw*DEG2RAD);
    inverseTurn_=MatrixRotateY(-yaw*DEG2RAD);
    wind=Vector3Transform(wind,turn);
    if(look_[Part::Hair].style) UpdateHair(dt,turn,wind);
    if(!look_[Part::Cape].style) return;
    body_.clear();
    for(const auto& c:colliders_) if(c.bone>=0) {
        Matrix m=MatrixMultiply(skin_[c.bone],turn);
        body_.push_back({c.center,c.extent,m,MatrixInvert(m),c.upper});
    }
    cloak_.Step(dt,time,MatrixMultiply(skin_[shoulder_],turn),wind,floor,body_);
}
void Wardrobe::Draw(Shader shader,Matrix world,bool portrait,MovingMeshes* capture,bool firstPerson) const {
    for(const auto& p:pieces_) {
        bool onHead=p.part==Part::Hair||p.part==Part::Ears||p.part==Part::Glasses;
        if(!p.Matches(look_[p.part].style)||(portrait&&!onHead)||(firstPerson&&onHead))continue;
        Color c=look_.ColorFor(p.part);
        if(p.part==Part::Ears && !look_[Part::Ears].dye && look_[Part::Ears].rgb<0)c=look_.ColorFor(Part::Face);
        if(p.ink=="shade") c=shade(c,.72f);
        else if(p.ink=="light") c=shade(c,1.19f);
        else if(p.ink=="gold") c={206,169,102,255};
        else if(p.ink=="silver") c={162,178,177,255};
        else if(p.ink=="strap") c={86,62,51,255};
        auto mat=model_.materials[model_.meshMaterial[p.mesh]]; mat.shader=shader;
        mat.maps[MATERIAL_MAP_ALBEDO].color=c;
        auto transform=MatrixMultiply(p.part==Part::Hair?hairFrame_:skin_[p.bone],world);
        if(capture)capture->push_back({&model_.meshes[p.mesh],transform});
        DrawMesh(model_.meshes[p.mesh],mat,transform);
    }
    if(look_.wornMask){
        auto box=[&](int slot,Vector3 at,Vector3 size,Color ink){
            int joint=wornBones_[slot];bool head=slot==0||(slot>=4&&slot<=6);
            if(!(look_.wornMask&(1u<<slot))||joint<0||(firstPerson&&head)||(portrait&&!head))return;
            Matrix local=MatrixMultiply(MatrixScale(size.x,size.y,size.z),MatrixTranslate(at.x,at.y,at.z));
            Matrix pose=MatrixMultiply(local,MatrixMultiply(skin_[joint],world));
            auto mat=wornMaterial_;mat.shader=shader;mat.maps[MATERIAL_MAP_ALBEDO].color=ink;
            DrawMesh(wornPiece_,mat,pose);if(capture)capture->push_back({&wornPiece_,pose});
        };
        constexpr Color green{70,106,86,255},bronze{169,123,66,255},gold{226,184,105,255},hide{110,73,54,255};
        box(0,{0,1.844f,0},{.48f,.068f,.38f},green);
        box(0,{0,1.779f,-.14f},{.47f,.12f,.095f},green);
        box(4,{0,1.733f,0},{.453f,.024f,.353f},bronze);
        box(4,{0,1.733f,.18f},{.032f,.040f,.016f},gold);
        for(int i=0;i<2;++i){
            float side=i?-1.f:1.f;
            box(5+i,{side*.226f,1.534f,.031f},{.027f,.052f,.022f},gold);
            box(8+i,{side*.257f,.894f,0},{.132f,.043f,.163f},bronze);
            box(10+i,{side*.257f,.790f,.052f},{.088f,.018f,.034f},gold);
        }
        box(7,{0,1.276f,.149f},{.038f,.065f,.021f},gold);
        box(12,{0,.949f,0},{.368f,.043f,.232f},hide);
        box(12,{0,.949f,.123f},{.055f,.041f,.019f},gold);
        box(13,{.11f,.156f,0},{.177f,.029f,.224f},bronze);
        box(14,{0,1.187f,-.165f},{.27f,.285f,.123f},hide);
        box(14,{0,1.27f,-.226f},{.278f,.106f,.034f},green);
        box(14,{0,1.225f,-.249f},{.036f,.052f,.014f},gold);
    }
    if(!portrait) cloak_.Draw(shader,print.Texture(),MatrixMultiply(inverseTurn_,world),capture);
}
void Wardrobe::Release() {
    if(wornPiece_.vaoId)UnloadMesh(wornPiece_);
    if(wornMaterial_.maps)MemFree(wornMaterial_.maps);
    cloak_.Release();print.Release();
    if(atlas_.data) UnloadImage(atlas_);
    if(faceAtlas_.data) UnloadImage(faceAtlas_);
    std::set<unsigned> freed;
    for(int i=0;i<model_.materialCount;++i) {
        auto tex=model_.materials[i].maps[MATERIAL_MAP_ALBEDO].texture;
        if(tex.id && tex.id!=rlGetTextureIdDefault() && freed.insert(tex.id).second) UnloadTexture(tex);
    }
    if(model_.meshCount) UnloadModel(model_);
}
