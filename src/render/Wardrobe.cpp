#include "render/Wardrobe.h"
#include "cgltf.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <memory>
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
constexpr Vector3 earCenter{.221f,1.588f,0};
constexpr Vector3 earExtent{.026f,.055f,.044f};

Vector3 ShapeEar(Vector3 p,int style) {
    struct Shape {float width,height,depth,flare,lift,sweep;};
    constexpr Shape shapes[]={
        {1,1,1,0,0,0},
        {.72f,.74f,.83f,0,0,0},
        {1.15f,.98f,1,.027f,.019f,.020f},
        {1.42f,1.02f,.94f,.015f,.038f,-.010f},
        {1.25f,1.14f,.94f,.058f,.032f,.032f}
    };
    if(style<=0 || style>=static_cast<int>(std::size(shapes))) return p;
    const auto& shape=shapes[style];
    constexpr float rootX=.208f;
    const float lateral=std::abs(p.x)-rootX;
    const float upper=std::clamp(.5f+(p.y-earCenter.y)/(2*earExtent.y),0.f,1.f);
    const float tip=std::clamp(lateral/.036f,0.f,1.f)*upper;
    p.x=std::copysign(rootX+lateral*shape.width+tip*shape.flare,p.x);
    p.y=earCenter.y+(p.y-earCenter.y)*shape.height+tip*shape.lift;
    p.z=p.z*shape.depth-tip*shape.sweep;
    return p;
}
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
    std::map<std::string,int> chainIds;
    const BoundingBox empty{{1e20f,1e20f,1e20f},{-1e20f,-1e20f,-1e20f}};
    bootBounds_.assign(OptionsFor(Part::Boots).styles.size(),{empty,empty});
    int mesh=0;
    for(size_t n=0;n<raw->nodes_count;++n) {
        const auto& node=raw->nodes[n]; if(!node.mesh) continue;
        std::string label=node.name?node.name:"";
        auto a=label.find('|'),b=label.find('|',a+1),number=label.find_first_of("123456789");
        if(a==std::string::npos || b==std::string::npos || number>=a || node.mesh->primitives_count!=1 || mesh>=model_.meshCount)
            throw std::runtime_error("Invalid wardrobe mesh binding: "+label);
        const std::pair<const char*,Part> names[]={{"Hair",Part::Hair},{"Shirt",Part::Shirt},{"Trousers",Part::Trousers},
            {"Boots",Part::Boots},{"Glasses",Part::Glasses},{"Cape",Part::Cape}};
        auto it=std::find_if(std::begin(names),std::end(names),[&](const auto& e){return label.substr(0,number)==e.first;});
        if(it==std::end(names)) throw std::runtime_error("Unknown wardrobe group: "+label);
        auto attachment=label.substr(a+1,b-a-1);
        const int joint=bone(attachment=="pelvis" && bone("hips_lower")>=0?"hips_lower":attachment);
        if(joint<0) throw std::runtime_error("Wardrobe joint is missing: "+label);
        int style=std::stoi(label.substr(number,a-number));
        if(it->second==Part::Boots&&size_t(style)<bootBounds_.size()&&(attachment.starts_with("foot.")||attachment.starts_with("ball."))){
            const auto box=GetMeshBoundingBox(model_.meshes[mesh]);
            auto& bounds=bootBounds_[style][attachment.ends_with(".R")?1:0];
            bounds.min=Vector3Min(bounds.min,box.min);bounds.max=Vector3Max(bounds.max,box.max);
        }
        auto d=label.find('|',b+1);
        pieces_.push_back({it->second,style,joint,mesh,label.substr(b+1,d==std::string::npos?d:d-b-1)});
        if(d!=std::string::npos && it->second==Part::Hair) {
            auto key=label.substr(0,a)+label.substr(d);
            auto [entry,isNew]=chainIds.emplace(key,static_cast<int>(locks_.size()));
            if(isNew) {Lock l;l.style=style;l.bone=joint;l.upward=label.substr(d+1)=="bun";locks_.push_back(l);}
            locks_[entry->second].meshes.push_back(mesh);
        }
        ++mesh;
    }
    for(auto& l:locks_) {
        BoundingBox box=GetMeshBoundingBox(model_.meshes[l.meshes.front()]);
        for(int m:l.meshes) {
            auto b=GetMeshBoundingBox(model_.meshes[m]);
            box.min=Vector3Min(box.min,b.min);box.max=Vector3Max(box.max,b.max);
        }
        l.anchor=Vector3Scale(Vector3Add(box.min,box.max),.5f);l.restTip=l.anchor;
        l.anchor.y=l.upward?box.min.y:box.max.y;l.restTip.y=l.upward?box.max.y:box.min.y;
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
    genderVertices_.clear();
    for(int m=0;m<player.meshCount;++m) {
        const Mesh& part=player.meshes[m];
        if(!part.vertices||!part.boneIds||!part.boneWeights) continue;
        for(int v=0;v<part.vertexCount;++v) {
            float torso=0,hips=0;
            for(int j=0;j<4;++j) {
                const int id=part.boneIds[v*4+j];const float weight=part.boneWeights[v*4+j];
                if(id<0||id>=player.boneCount)continue;
                const std::string_view name=player.bones[id].name;
                if(name=="spine_02")torso+=weight;
                else if(name=="spine_01")torso+=weight*.45f;
                else if(name=="pelvis" || name=="hips_lower")hips+=weight;
            }
            if(torso>0||hips>0) genderVertices_.push_back({part.vertices+v*3,
                {part.vertices[v*3],part.vertices[v*3+1],part.vertices[v*3+2]},torso,hips});
        }
    }
    hairHeights_.resize(OptionsFor(Part::Hair).styles.size());
    for(const auto& piece:pieces_) if(piece.part==Part::Hair) {
        const float top=GetMeshBoundingBox(model_.meshes[piece.mesh]).max.y;
        hairHeights_[piece.style]=std::max(hairHeights_[piece.style],top-1.836f);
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
            if(tile==0 && std::abs(std::abs(p[0])-earCenter.x)<=earExtent.x &&
               std::abs(p[1]-earCenter.y)<=earExtent.y && std::abs(p[2]-earCenter.z)<=earExtent.z)
                tile=4;
            if(tile==4 || tile==5)
                features_.push_back({p,{p[0],p[1],p[2]},tile});
        }
    }
    if(!skinTexture_.id) throw std::runtime_error("Wayfarer dye atlas not found");
    atlas_=LoadImageFromTexture(skinTexture_);
    ImageFormat(&atlas_,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if(faceTexture_.id) {
        faceAtlas_=LoadImageFromTexture(faceTexture_);
        ImageFormat(&faceAtlas_,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetTextureFilter(faceTexture_,TEXTURE_FILTER_POINT);
    }
    TraceLog(LOG_INFO,"WARDROBE: bound %d modules and %d feature vertices",mesh,static_cast<int>(features_.size()));
}

void Wardrobe::Apply(Model& player,const Appearance& look) {
    if(!model_.meshCount) return;
    const bool bodyChanged=mouthFrame_<0||look_.parts!=look.parts||look_.female!=look.female;
    look_=look;
    hairClearance_=hairHeights_[look[Part::Hair].style];
    print.Compose(look);
    cloak_.Configure(look[Part::Cape].style);
    if(!bodyChanged) return;
    int currentFrame=std::max(0,mouthFrame_);
    mouthFrame_=-1;
    SetMouthFrame(currentFrame);
    for(auto& v:genderVertices_) {
        const float shape=look.female?1.f-.075f*v.torso+.085f*v.hips:1.f;
        v.xyz[0]=v.original.x*shape;v.xyz[1]=v.original.y;v.xyz[2]=v.original.z;
    }
    Color skin=look.ColorFor(Part::Face),iris=look.ColorFor(Part::Eyes),nose=look.ColorFor(Part::Nose);
    if(faceAtlas_.data) {
        auto face=ImageCopy(faceAtlas_);
        auto* pixels=static_cast<Color*>(face.data);
        for(int y=0;y<face.height;++y) for(int x=0;x<face.width;++x) {
            auto& c=pixels[y*face.width+x];
            const int row=y/32;
            if(c.r==239 && c.g==181 && c.b==136) c=skin;
            else if(row==5 && c.r<180 && c.r!=37) c=dye(c,iris,{59,152,159,255});
            else if(row==4 || (row==6 && c.r<200)) {
                const auto& brows=look[Part::Brows];
                Color tint=look.ColorFor(brows.dye==0 && brows.rgb<0?Part::Hair:Part::Brows);
                c=dye(c,tint,{117,83,71,255});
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
        if(tile<20 && tile!=6 && tile!=7) c=dye(c,tile==5?nose:skin,{239,181,136,255});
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
    for(const auto& f:features_) {
        Vector3 p=f.original;
        if(f.tile==4) {
            p=ShapeEar(p,look[Part::Ears].style);
        } else if(f.tile==5) {
            int s=look[Part::Nose].style;
            p.x*=s==1?1.22f:s==2?.85f:1.f;
            p.y=1.577f+(p.y-1.577f)*(s==1?.72f:s==2?1.28f:1.f);
            p.z=.15f+(p.z-.15f)*(s==2?1.40f:1.f);
        }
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
void Wardrobe::UpdateHair(float dt,Matrix turn,Vector3 wind) {
    for(auto& lock:locks_) {
        if(lock.style!=look_[Part::Hair].style) {lock.ready=false;continue;}
        const Matrix frame=MatrixMultiply(skin_[lock.bone],turn);
        const auto root=Vector3Transform(lock.anchor,frame),goal=Vector3Transform(lock.restTip,frame);
        float length=Vector3Distance(root,goal);
        if(length<.001f) continue;
        if(!lock.ready) {lock.tip=goal;lock.velocity={};lock.ready=true;}
        int steps=std::max(1,int(std::ceil(dt*120)));
        float step=std::min(dt,.08f)/steps;
        for(int k=0;k<steps;++k) {
            float stiffness=std::clamp(38.f/length,155.f,590.f);
            Vector3 acceleration=Vector3Add(Vector3Scale(Vector3Subtract(goal,lock.tip),stiffness),
                                           Vector3Add({0,-1.5f,0},Vector3Scale(wind,.26f)));
            lock.velocity=Vector3Scale(Vector3Add(lock.velocity,Vector3Scale(acceleration,step)),std::exp(-11.f*step));
            Vector3 next=Vector3Add(lock.tip,Vector3Scale(lock.velocity,step));
            Vector3 lag=Vector3ClampValue(Vector3Subtract(next,goal),0,length*.58f);
            next=Vector3Add(root,Vector3Scale(Vector3Normalize(Vector3Subtract(Vector3Add(goal,lag),root)),length));
            if(step>0) lock.velocity=Vector3Scale(Vector3Subtract(next,lock.tip),1.f/step);
            lock.tip=next;
        }
        const Matrix inverseFrame=MatrixInvert(frame);
        auto tip=Vector3Transform(lock.tip,inverseFrame);
        auto restAxis=Vector3Subtract(lock.restTip,lock.anchor);
        auto rotation=QuaternionFromVector3ToVector3(Vector3Normalize(restAxis),Vector3Normalize(Vector3Subtract(tip,lock.anchor)));
        for(int index:lock.meshes) {
            auto& m=model_.meshes[index];deformed_.resize(m.vertexCount);normals_.resize(m.vertexCount);
            const auto* base=reinterpret_cast<const Vector3*>(m.vertices);
            const auto* normal=reinterpret_cast<const Vector3*>(m.normals);
            Vector3 radial{lock.anchor.x,0,lock.anchor.z};
            if(lock.anchor.y>1.86f && Vector3LengthSqr(radial)<.018f) radial={0,1,0};
            if(Vector3LengthSqr(radial)<.00001f) radial={0,0,-1};
            Matrix rotationFrame=frame;rotationFrame.m12=rotationFrame.m13=rotationFrame.m14=0;
            const Vector3 outward=Vector3Normalize(Vector3Transform(radial,rotationFrame));
            for(int v=0;v<m.vertexCount;++v) {
                Vector3 delta=Vector3Subtract(base[v],lock.anchor);
                float weight=std::clamp(Vector3DotProduct(delta,restAxis)/Vector3LengthSqr(restAxis),0.f,1.f);
                auto bend=QuaternionNlerp(QuaternionIdentity(),rotation,weight);
                deformed_[v]=Vector3Add(lock.anchor,Vector3RotateByQuaternion(delta,bend));
                auto point=Vector3Transform(deformed_[v],frame);
                point=OutsideBody(point,outward,body_,true);
                deformed_[v]=Vector3Transform(point,inverseFrame);
                normals_[v]=Vector3RotateByQuaternion(normal[v],bend);
            }
            int bytes=m.vertexCount*3*sizeof(float);
            UpdateMeshBuffer(m,0,deformed_.data(),bytes,0);UpdateMeshBuffer(m,2,normals_.data(),bytes,0);
        }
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
    skin_=skin;

    float speed=clip.starts_with("Run") ? 10.f : clip.starts_with("Walk") ? 4.f : clip.starts_with("Fly") ? 7.f : 0.f;
    Vector3 wind{0,0,clip.ends_with("Backward") ? speed*.6f : -speed};
    const auto turn=MatrixRotateY(yaw*DEG2RAD);
    inverseTurn_=MatrixRotateY(-yaw*DEG2RAD);
    wind=Vector3Transform(wind,turn);
    if(!look_[Part::Hair].style && !look_[Part::Cape].style) return;
    body_.clear();
    for(const auto& c:colliders_) if(c.bone>=0) {
        Matrix m=MatrixMultiply(skin[c.bone],turn);
        body_.push_back({c.center,c.extent,m,MatrixInvert(m),c.upper});
    }
    UpdateHair(dt,turn,wind);
    if(!look_[Part::Cape].style) return;
    cloak_.SetClip(clip);
    cloak_.Step(dt,time,MatrixMultiply(skin[shoulder_],turn),wind,floor,body_);
}
void Wardrobe::Draw(Shader shader,Matrix world,bool portrait,MovingMeshes* capture,bool firstPerson) const {
    for(const auto& p:pieces_) {
        bool onHead=p.part==Part::Hair||p.part==Part::Glasses;
        if(look_[p.part].style!=p.style||(portrait&&!onHead)||(firstPerson&&onHead))continue;
        Color c=look_.ColorFor(p.part);
        if(p.ink=="shade") c=shade(c,.72f);
        else if(p.ink=="light") c=shade(c,1.19f);
        else if(p.ink=="gold") c={206,169,102,255};
        else if(p.ink=="silver") c={162,178,177,255};
        else if(p.ink=="strap") c={86,62,51,255};
        auto mat=model_.materials[model_.meshMaterial[p.mesh]]; mat.shader=shader;
        mat.maps[MATERIAL_MAP_ALBEDO].color=c;
        auto transform=MatrixMultiply(skin_[p.bone],world);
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
