#include "render/LookThumbnails.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <set>
#include <string_view>

namespace {
struct Framing {float y,height,side,front,rise;float targetX=0,targetZ=0;};
Framing Frame(Part p) {
    switch(p) {
        case Part::Hair: return {1.66f,.75f,.53f,2.f,.22f};
        case Part::Face:case Part::Eyes:case Part::Mouth:case Part::Brows:case Part::Glasses:return {1.63f,.49f,.12f,2,.04f};
        case Part::Nose:return {1.60f,.46f,.79f,2,.04f};
        case Part::Ears:return {1.602f,.210f,-.62f,1.9f,.10f,-.239f,.024f};
        case Part::Shirt:return {1.18f,.81f,.6f,2,.15f};
        case Part::Trousers:return {.54f,1.15f,.56f,2,.12f};
        case Part::Boots:return {.27f,.65f,.66f,2,.22f};
        case Part::Cape:return {.96f,1.30f,.73f,-2,.10f};
        default:return {.94f,2.14f,.64f,2.8f,.22f};
    }
}
}
void LookThumbnails::Initialize(Dummy& body,bool female,const std::filesystem::path& images) {
    const auto file=female?"assets/models/player_female.glb":"assets/models/player.glb";
    body.model=LoadModel(file);
    body.clothes.Bind(body.model);body.clothes.print.SetDirectory(images);
    body.rig.Bind(body.model);
    body.pose.assign(body.model.bindPose,body.model.bindPose+body.model.boneCount);
    int n=0;auto clips=LoadModelAnimations(file,&n);
    for(int i=0;i<n;++i) if(std::string_view(clips[i].name)=="Idle" && clips[i].frameCount && IsModelAnimationValid(body.model,clips[i])) {
        body.pose.assign(clips[i].framePoses[0],clips[i].framePoses[0]+body.model.boneCount);break;
    }
    if(clips) UnloadModelAnimations(clips,n);
    if(!shader_.id)shader_=LoadShader("shaders/catalog.vert","shaders/catalog.frag");
    for(int i=0;i<body.model.materialCount;++i) body.model.materials[i].shader=shader_;
}
void LookThumbnails::Paint(Slot& slot,Dummy& body,const Appearance& look,Part focus) {
    const bool full=focus==Part::Count;
    const bool square=!full && OptionsFor(focus).styles.size()<=3;
    const int w=full?160:square?192:216,h=(full || square)?192:140;
    if(slot.target.id && slot.target.texture.width!=w) {UnloadRenderTexture(slot.target);slot.target={};}
    if(!slot.target.id) {
        slot.target=LoadRenderTexture(w,h);
        SetTextureFilter(slot.target.texture,TEXTURE_FILTER_BILINEAR);
    }
    slot.look=look;slot.focus=focus;
    body.clothes.Apply(body.model,look);
    auto posed=body.pose;
    body.rig.Body(posed,look.female,look.chestSize,0,0);
    body.rig.Skin(body.model,posed);
    body.clothes.Update(body.rig.SkinMatrices(),1.f/60,0,"Idle",0,0);
    auto f=Frame(focus);
    if(focus==Part::Hair && look[focus].style==7) {f.side=1.65f;f.front=-1.25f;f.y=1.63f;f.height=.79f;}
    if(focus==Part::Hair && look[focus].style==8) {f.side=.92f;f.front=-2.f;f.y=1.64f;f.height=.77f;}
    Vector3 target{f.targetX,f.y,f.targetZ};
    Camera3D camera{Vector3Add(target,{f.side,f.rise,f.front}),target,{0,1,0},f.height,CAMERA_ORTHOGRAPHIC};
    BeginTextureMode(slot.target);ClearBackground(BLANK);BeginMode3D(camera);
    DrawModel(body.model,{},1,WHITE);
    body.clothes.Draw(shader_,MatrixIdentity());
    EndMode3D();EndTextureMode();
}
void LookThumbnails::Prepare(const std::vector<Appearance>& looks,Part focus,const std::filesystem::path& images) {
    if(looks.empty()) return;

    if(slots_.size()<looks.size()) slots_.resize(looks.size());
    for(size_t i=0;i<looks.size();++i) {
        auto& slot=slots_[i];
        if(!slot.target.id || slot.focus!=focus || slot.look!=looks[i]) {
            auto& body=bodies_[looks[i].female];
            if(!body.model.meshCount)Initialize(body,looks[i].female,images);
            Paint(slot,body,looks[i],focus);
        }
    }
}
Texture2D LookThumbnails::At(int index) const {
    return index>=0 && static_cast<size_t>(index)<slots_.size()?slots_[index].target.texture:Texture2D{};
}
void LookThumbnails::Release() {
    for(auto& s:slots_) if(s.target.id) UnloadRenderTexture(s.target);
    for(auto& body:bodies_){
        body.clothes.Release();
        if(body.model.meshCount) {
            std::set<unsigned> seen;
            for(int i=0;i<body.model.materialCount;++i) {
                auto t=body.model.materials[i].maps[MATERIAL_MAP_ALBEDO].texture;
                if(t.id && t.id!=rlGetTextureIdDefault() && seen.insert(t.id).second) UnloadTexture(t);
            }
            UnloadModel(body.model);
        }
    }
    if(shader_.id) UnloadShader(shader_);
}
