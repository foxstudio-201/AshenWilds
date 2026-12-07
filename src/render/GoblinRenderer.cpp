#include "render/ItemContact.h"
#include "render/GoblinRenderer.h"
#include "render/HeldItemPose.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace wilds {
namespace {
const std::filesystem::path folder="assets/models/mobs/goblin";
template<class T> T read(std::istream& in){
    T v{};
    if(!in.read(reinterpret_cast<char*>(&v),sizeof(v)))throw std::runtime_error("Incomplete goblin asset");
    return v;
}
std::vector<BlockVertex> vertices(std::istream& in){
    auto count=read<unsigned>(in);
    if(!count||count%3||count>1000000)throw std::runtime_error("Invalid goblin geometry");
    std::vector<BlockVertex> result(count);
    static_assert(sizeof(BlockVertex)==sizeof(float)*8);
    if(!in.read(reinterpret_cast<char*>(result.data()),sizeof(BlockVertex)*count))throw std::runtime_error("Incomplete goblin mesh");
    return result;
}
Mesh upload(const std::vector<BlockVertex>& src){
    Mesh mesh{};
    mesh.vertexCount=int(src.size());mesh.triangleCount=mesh.vertexCount/3;
    mesh.vertices=static_cast<float*>(MemAlloc(mesh.vertexCount*3*sizeof(float)));
    mesh.normals=static_cast<float*>(MemAlloc(mesh.vertexCount*3*sizeof(float)));
    mesh.texcoords=static_cast<float*>(MemAlloc(mesh.vertexCount*2*sizeof(float)));
    mesh.colors=static_cast<unsigned char*>(MemAlloc(mesh.vertexCount*4));
    std::memset(mesh.colors,255,mesh.vertexCount*4);
    for(int i=0;i<mesh.vertexCount;++i){
        std::memcpy(mesh.vertices+i*3,&src[i].position,sizeof(Vector3));
        std::memcpy(mesh.normals+i*3,&src[i].normal,sizeof(Vector3));
        std::memcpy(mesh.texcoords+i*2,&src[i].uv,sizeof(Vector2));
    }
    UploadMesh(&mesh,false);return mesh;
}
void uniform(Shader shader,const char* name,int value){
    SetShaderValue(shader,GetShaderLocation(shader,name),&value,SHADER_UNIFORM_INT);
}
void glow(Shader shader,Vector3 value){
    SetShaderValue(shader,GetShaderLocation(shader,"emission"),&value,SHADER_UNIFORM_VEC3);
}
}
BlockModel LoadItemMesh(const std::filesystem::path& path,int atlasTile){
    std::ifstream in(path,std::ios::binary);
    auto verts=vertices(in);
    BlockModel model(verts.size()/3);
    for(size_t i=0;i<model.size();++i){
        auto& t=model[i];t.material=atlasTile;t.face=AllFaces;
        std::copy_n(verts.begin()+i*3,3,t.vertices.begin());
    }
    return model;
}
Mesh LoadCreatureMesh(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);
    return LoadCreatureMesh(in);
}
Mesh LoadCreatureMesh(std::istream& in){
    return upload(vertices(in));
}
void PaintMobItems(Image& atlas){
    Image mask=LoadImage("assets/models/items/spawn_egg_mask.png");
    if(mask.width!=64||mask.height!=32)throw std::runtime_error("Invalid spawn egg mask");
    for(const auto& egg:SpawnEggs){
        Image tile=GenImageColor(mask.width,mask.height,WHITE);
        auto pixels=static_cast<Color*>(tile.data);
        for(int y=0;y<mask.height;++y)for(int x=0;x<mask.width;++x){
            Color m=GetImageColor(mask,x,y);
            const auto& rgb=m.g>=128?egg.spots:egg.shell;
            pixels[y*mask.width+x]={static_cast<unsigned char>(rgb[0]*m.r/255),
                static_cast<unsigned char>(rgb[1]*m.r/255),static_cast<unsigned char>(rgb[2]*m.r/255),255};
        }
        int index=int(egg.species);
        ImageDraw(&atlas,tile,{0,0,64,32},{float(egg.tile%4*128+index%2*64),float(egg.tile/4*128+index/2*32),64,32},WHITE);
        UnloadImage(tile);
    }
    for(int i=0;i<DragonCount+HatchCount;++i){
        Image tile{};
        if(i<DragonCount){
            auto skin=LoadImage((std::filesystem::path("assets/models/mobs/dragon")/(std::string(DragonBreeds[i].id)+".png")).string().c_str());
            if(!skin.data)throw std::runtime_error("Missing dragon egg colours");
            Color shell{95,102,119,255},spots{220,198,151,255};
            int sumR=0,sumG=0,sumB=0,count=0,bright=-1;
            for(int y=0;y<skin.height;y+=3)for(int x=0;x<skin.width;x+=3){
                auto c=GetImageColor(skin,x,y);
                if(c.a<150)continue;
                sumR+=c.r;sumG+=c.g;sumB+=c.b;++count;
                int chroma=std::max({c.r,c.g,c.b})-std::min({c.r,c.g,c.b});
                int score=chroma*4+c.r+c.g+c.b;
                if(score>bright){spots=c;bright=score;}
            }
            if(count)shell={static_cast<unsigned char>(sumR/count),static_cast<unsigned char>(sumG/count),static_cast<unsigned char>(sumB/count),255};
            UnloadImage(skin);
            tile=GenImageColor(mask.width,mask.height,WHITE);
            for(int y=0;y<mask.height;++y)for(int x=0;x<mask.width;++x){
                auto m=GetImageColor(mask,x,y),c=m.g>=128?spots:shell;
                ImageDrawPixel(&tile,x,y,{static_cast<unsigned char>(c.r*m.r/255),static_cast<unsigned char>(c.g*m.r/255),static_cast<unsigned char>(c.b*m.r/255),255});
            }
        }else{
            tile=LoadImage((std::filesystem::path("assets/models/mobs/dragon/textures/egg")/(std::string(HatchTexture(i-DragonCount))+".png")).string().c_str());
        }
        if(!tile.data)throw std::runtime_error("Missing hatching egg texture");
        ImageResizeNN(&tile,32,16);
        int atlasTile=DragonEggTile(i);
        ImageDraw(&atlas,tile,{0,0,32,16},{float(atlasTile%4*128+DragonEggLeft(i)),float(atlasTile/4*128+DragonEggTop(i)),32,16},WHITE);
        UnloadImage(tile);
    }
    Image riding=LoadImage("assets/models/items/dragon_riding.png");
    if(riding.width!=32||riding.height!=16)throw std::runtime_error("Missing riding equipment palette");
    ImageDraw(&atlas,riding,{0,0,32,16},{480,4080,32,16},WHITE);
    UnloadImage(riding);
    UnloadImage(mask);
    int id=124;
    for(auto name:{"stone_axe.png","wooden_club.png"}){
        Image image=LoadImage((folder/name).string().c_str());
        if(image.width!=64||image.height!=64)throw std::runtime_error("Invalid goblin weapon texture");
        float width=id==125?64.f:128.f;
        ImageResizeNN(&image,int(width),128);
        ImageDraw(&atlas,image,{0,0,width,128},{float(id%4*128),float(id/4*128),width,128},WHITE);
        if(id==125){
            auto sword=LoadImage("assets/models/items/iron_short_sword.png");
            ImageResizeNN(&sword,64,128);
            ImageDraw(&atlas,sword,{0,0,64,128},{192,3968,64,128},WHITE);
            UnloadImage(sword);
        }
        UnloadImage(image);++id;
    }
}
void GoblinRenderer::Load(){
    std::ifstream in(folder/"goblin.rig",std::ios::binary);
    if(read<unsigned>(in)!=0x32475741)throw std::runtime_error("Invalid goblin rig");
    unsigned bones=read<unsigned>(in),parts=read<unsigned>(in),clips=read<unsigned>(in);
    if(bones<2||bones>128||parts>256||clips!=clips_.size())throw std::runtime_error("Invalid goblin skeleton");
    for(unsigned i=0;i<bones;++i){
        std::string name(read<uint8_t>(in),' ');
        in.read(name.data(),name.size());
        bones_.push_back({name,read<float>(in)});
        if(name=="head")head_=i;
        if(name=="neck")neck_=i;
        if(name=="pelvis")pelvis_=i;
        if(name=="head"||name=="neck"||name=="jaw"||name.starts_with("ear.")||name.starts_with("brow."))face_.push_back(i);
    }
    faceForward_=read<Vector3>(in);
    for(unsigned i=0;i<parts;++i){
        auto joint=read<unsigned>(in),material=read<unsigned>(in);
        if(joint>=bones||material>2)throw std::runtime_error("Invalid goblin binding");
        auto mesh=upload(vertices(in));auto bounds=GetMeshBoundingBox(mesh);
        parts_.push_back({joint,material,mesh,Vector3Scale(Vector3Add(bounds.min,bounds.max),.5f)});
    }
    for(auto& clip:clips_){
        unsigned count=read<unsigned>(in);clip.duration=read<float>(in);
        if(count<2||count>2000||!(clip.duration>0))throw std::runtime_error("Invalid goblin clip");
        clip.samples.resize(count);
        for(auto& sample:clip.samples){
            for(unsigned i=0;i<bones;++i){auto p=read<Vector3>(in);sample.pose.push_back({p,read<Quaternion>(in)});}
            sample.eyes=read<Vector4>(in);
        }
    }
    skin_=LoadMaterialDefault();body_=LoadTexture((folder/"body.png").string().c_str());
    Image sheet=LoadImage((folder/"eyes.png").string().c_str());
    if(!body_.id||sheet.width!=288||sheet.height!=96)throw std::runtime_error("Missing goblin paint");
    for(int i=0;i<27;++i){
        Image eye=ImageFromImage(sheet,{float(i%9*32),float(i/9*32),32,32});eyes_[i]=LoadTextureFromImage(eye);UnloadImage(eye);
    }
    UnloadImage(sheet);
    Image light=GenImageColor(2,2,{167,250,107,255});orbColor_=LoadTextureFromImage(light);UnloadImage(light);
    std::vector<BlockVertex> facets;
    for(int side=0;side<4;++side)for(int half:{1,-1}){
        float a=side*PI*.5f,b=a+PI*.5f;
        Vector3 p{0,half*.125f,0},q{.085f*std::cos(a),0,.085f*std::sin(a)},r{.085f*std::cos(b),0,.085f*std::sin(b)};
        if(half==1)std::swap(q,r);
        Vector3 n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(q,p),Vector3Subtract(r,p)));
        for(auto v:{p,q,r})facets.push_back({v,n,{.5f,.5f}});
    }
    orb_=upload(facets);
}
void GoblinRenderer::Release(){
    bones_.clear();face_.clear();ClearCorpses();
    for(auto& p:parts_)UnloadMesh(p.mesh);
    parts_.clear();for(auto& clip:clips_)clip.samples.clear();
    if(orb_.vaoId)UnloadMesh(orb_);
    if(body_.id)UnloadTexture(body_);
    if(orbColor_.id)UnloadTexture(orbColor_);
    for(auto eye:eyes_)if(eye.id)UnloadTexture(eye);
    if(skin_.maps)MemFree(skin_.maps);
    skin_={};body_={};orb_={};orbColor_={};eyes_={};
}
void GoblinRenderer::Evaluate(const Goblin& g,Vector4& eye,GoblinPose& pose) const{
    struct Frames {const Sample *a,*b;float t;};
    auto frames=[&](GoblinAct act,float time){
        const auto& clip=clips_[int(act)];
        bool once=act==GoblinAct::Attack||act==GoblinAct::Detect||act==GoblinAct::Jump;
        float phase=once?std::clamp(time/clip.duration,0.f,1.f):std::fmod(time,clip.duration)/clip.duration;
        float f=phase*(clip.samples.size()-1);
        size_t a=size_t(f),b=std::min(a+1,clip.samples.size()-1);
        return Frames{&clip.samples[a],&clip.samples[b],f-a};
    };
    auto prev=frames(g.previous,g.previousPhase),cur=frames(g.clip,g.phase);
    float mix=g.blend*g.blend*(3-2*g.blend);
    auto joint=[](Frames f,size_t i){
        auto a=f.a->pose[i],b=f.b->pose[i];
        return Joint{Vector3Lerp(a.offset,b.offset,f.t),QuaternionSlerp(a.rotation,b.rotation,f.t)};
    };
    Matrix base=MatrixRotateY(g.yaw);
    if(g.state==GoblinState::Roll){
        float u=std::clamp(1-g.timer/.48f,0.f,1.f);
        Matrix roll=MatrixMultiply(MatrixTranslate(0,-.72f,0),MatrixRotateZ(-g.side*2*PI*u));
        base=MatrixMultiply(MatrixMultiply(roll,MatrixTranslate(0,.72f,0)),base);
    }
    base=MatrixMultiply(base,MatrixTranslate(g.x,g.y,g.z));
    pose.resize(bones_.size());
    for(size_t i=0;i<cur.a->pose.size();++i){
        Joint value=joint(cur,i);
        if(mix<1){auto old=joint(prev,i);value={Vector3Lerp(old.offset,value.offset,mix),QuaternionSlerp(old.rotation,value.rotation,mix)};}
        auto mat=QuaternionToMatrix(value.rotation);mat.m12=value.offset.x;mat.m13=value.offset.y;mat.m14=value.offset.z;
        pose[i]=mat;
    }
    if(g.gazeWeight>.001f){
        Matrix head=pose[head_];head.m12=head.m13=head.m14=0;
        auto forward=Vector3Normalize(Vector3Transform(faceForward_,head));
        Vector3 target{std::sin(g.headTurn)*std::cos(g.headPitch),std::sin(g.headPitch),std::cos(g.headTurn)*std::cos(g.headPitch)};
        auto q=QuaternionFromVector3ToVector3(forward,target);
        auto turn=QuaternionToMatrix(QuaternionSlerp(QuaternionIdentity(),q,g.gazeWeight));
        auto n=pose[neck_];
        Matrix pivot=MatrixMultiply(MatrixMultiply(MatrixTranslate(-n.m12,-n.m13,-n.m14),turn),MatrixTranslate(n.m12,n.m13,n.m14));
        for(int i:face_)pose[i]=MatrixMultiply(pose[i],pivot);
    }
    for(auto& m:pose)m=MatrixMultiply(m,base);
    auto gaze=[](Frames f){return QuaternionLerp(f.a->eyes,f.b->eyes,f.t);};
    eye=QuaternionLerp(gaze(prev),gaze(cur),mix);
    eye.x*=1-g.gazeWeight;eye.y*=1-g.gazeWeight;
    float clock=std::fmod(g.age+.17f*g.id,4.3f);
    float blink=std::clamp(std::min((clock-3.45f)/.085f,(3.69f-clock)/.13f),0.f,1.f);
    eye.z=std::max(eye.z,blink);eye.w=std::max(eye.w,blink);
}
std::optional<MobView> GoblinRenderer::Eyes(const Goblin& g) const{
    if(bones_.empty())return {};
    Vector4 tracking;Evaluate(g,tracking,scratchPose_);
    auto head=scratchPose_[head_];Vector3 eye{};int count=0;
    for(const auto& p:parts_)if(p.material==1||p.material==2){
        eye=Vector3Add(eye,Vector3Transform(p.center,scratchPose_[p.joint]));
        ++count;
    }
    if(!count)return {};
    eye=Vector3Scale(eye,1.f/count);head.m12=head.m13=head.m14=0;
    auto forward=Vector3Normalize(Vector3Transform(faceForward_,head));
    return MobView{{eye.x,eye.y,eye.z},{forward.x,forward.y,forward.z}};
}
void GoblinRenderer::DrawPose(const GoblinPose& pose,Vector4 eye,Material terrain) const{
    auto mat=skin_;mat.shader=terrain.shader;
    uniform(mat.shader,"tileAtlas",0);
    uniform(mat.shader,"worldSurface",0);
    for(auto& part:parts_){
        auto texture=body_;
        if(part.material){
            int x=int(std::round(std::clamp(eye.x*(part.material==1?1.f:-1.f),-1.f,1.f)))+1;
            int y=int(std::round(std::clamp(eye.y,-1.f,1.f)))+1;
            float lid=part.material==1?eye.z:eye.w;
            texture=eyes_[(lid>.78f?2:lid>.28f?1:0)*9+y*3+x];
        }
        uniform(mat.shader,"playerCutout",int(part.material!=0));
        mat.maps[MATERIAL_MAP_DIFFUSE].texture=texture;
        DrawMesh(part.mesh,mat,pose[part.joint]);
    }
    uniform(mat.shader,"playerCutout",0);
    uniform(mat.shader,"tileAtlas",1);
    uniform(mat.shader,"worldSurface",1);
}
bool GoblinRenderer::Touches(const Goblin& g,const ItemContact& item) const{
    Vector4 eye;Evaluate(g,eye,scratchPose_);
    for(const auto& part:parts_)if(item.Touches(part.mesh,scratchPose_[part.joint]))return true;
    return false;
}
void GoblinRenderer::Draw(const Goblin& g,Material terrain,const Mesh* held) const{
    Vector4 eye;
    Evaluate(g,eye,scratchPose_);
    DrawPose(scratchPose_,eye,terrain);
    if(held){
        uniform(terrain.shader,"worldSurface",0);
        DrawMesh(*held,terrain,HeldItemPose(g.weapon,scratchPose_.back(),g.yaw));
        uniform(terrain.shader,"worldSurface",1);
    }
}
void GoblinRenderer::UpdateCorpses(const VoxelWorld& world,const GoblinRagdoll::Contacts* contacts){
    if(corpses_.empty()&&world.goblinCorpses.empty())return;
    std::erase_if(corpses_,[&](const auto& entry){return std::none_of(world.goblinCorpses.begin(),world.goblinCorpses.end(),
        [&](const auto& c){return c.pose.id==entry.first;});});
    for(const auto& c:world.goblinCorpses){
        auto [it,fresh]=corpses_.try_emplace(c.pose.id);
        if(fresh){Vector4 eyes;Evaluate(c.pose,eyes,scratchPose_);it->second.Begin(c,bones_,scratchPose_);}
        it->second.Update(world,c.age,GoblinCorpse::RestTime,1.8f,contacts);
    }
}
void GoblinRenderer::DrawCorpse(uint32_t id,Material terrain) const{
    DrawPose(corpses_.at(id).pose,{0,0,1,1},terrain);
}
Vector3 GoblinRenderer::CorpseCenter(uint32_t id) const{
    auto m=corpses_.at(id).pose[pelvis_];return {m.m12,m.m13,m.m14};
}
void GoblinRenderer::DrawOrb(const ExperienceOrb& orb,Material terrain) const{
    auto mat=skin_;mat.shader=terrain.shader;mat.maps[MATERIAL_MAP_DIFFUSE].texture=orbColor_;
    uniform(mat.shader,"tileAtlas",0);uniform(mat.shader,"worldSurface",0);
    glow(mat.shader,{.38f,.93f,.13f});
    auto pose=MatrixMultiply(MatrixRotateY(orb.age*2.2f),MatrixTranslate(orb.x,orb.y+.09f+.04f*std::sin(orb.age*4),orb.z));
    DrawMesh(orb_,mat,pose);
    glow(mat.shader,{});uniform(mat.shader,"tileAtlas",1);uniform(mat.shader,"worldSurface",1);
}
}
