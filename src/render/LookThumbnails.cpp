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
void LookThumbnails::Initialize(const std::filesystem::path& images) {
    constexpr auto file="assets/models/player.glb";
    dummy_=LoadModel(file);
    clothes_.Bind(dummy_);clothes_.print.SetDirectory(images);
    rig_.Bind(dummy_);
    pose_.assign(dummy_.bindPose,dummy_.bindPose+dummy_.boneCount);
    int n=0;auto clips=LoadModelAnimations(file,&n);
    for(int i=0;i<n;++i) if(std::string_view(clips[i].name)=="Idle" && clips[i].frameCount && IsModelAnimationValid(dummy_,clips[i])) {
        pose_.assign(clips[i].framePoses[0],clips[i].framePoses[0]+dummy_.boneCount);break;
    }
    if(clips) UnloadModelAnimations(clips,n);
    shader_=LoadShader("shaders/catalog.vert","shaders/catalog.frag");
    for(int i=0;i<dummy_.materialCount;++i) dummy_.materials[i].shader=shader_;
}
void LookThumbnails::Paint(Slot& slot,const Appearance& look,Part focus) {
    const bool full=focus==Part::Count;
    const bool square=!full && OptionsFor(focus).styles.size()<=3;
    const int w=full?160:square?192:216,h=(full || square)?192:140;
    if(slot.target.id && slot.target.texture.width!=w) {UnloadRenderTexture(slot.target);slot.target={};}
    if(!slot.target.id) {
        slot.target=LoadRenderTexture(w,h);
        SetTextureFilter(slot.target.texture,TEXTURE_FILTER_BILINEAR);
    }
    slot.look=look;slot.focus=focus;
    clothes_.Apply(dummy_,look);
    auto body=pose_;
    rig_.Body(body,look.female,look.chestSize,0,0);
    rig_.Skin(dummy_,body);
    clothes_.Update(rig_.SkinMatrices(),1.f/60,0,"Idle",0,0);
    auto f=Frame(focus);
    if(focus==Part::Hair && look[focus].style==7) {f.side=1.65f;f.front=-1.25f;f.y=1.63f;f.height=.79f;}
    if(focus==Part::Hair && look[focus].style==8) {f.side=.92f;f.front=-2.f;f.y=1.64f;f.height=.77f;}
    Vector3 target{f.targetX,f.y,f.targetZ};
    Camera3D camera{Vector3Add(target,{f.side,f.rise,f.front}),target,{0,1,0},f.height,CAMERA_ORTHOGRAPHIC};
    BeginTextureMode(slot.target);ClearBackground(BLANK);BeginMode3D(camera);
    DrawModel(dummy_,{},1,WHITE);
    clothes_.Draw(shader_,MatrixIdentity());
    EndMode3D();EndTextureMode();
}
void LookThumbnails::Prepare(const std::vector<Appearance>& looks,Part focus,const std::filesystem::path& images) {
    if(looks.empty()) return;
    if(!dummy_.meshCount) Initialize(images);
    if(slots_.size()<looks.size()) slots_.resize(looks.size());
    for(size_t i=0;i<looks.size();++i) {
        auto& slot=slots_[i];
        if(!slot.target.id || slot.focus!=focus || slot.look!=looks[i]) Paint(slot,looks[i],focus);
    }
}
Texture2D LookThumbnails::At(int index) const {
    return index>=0 && static_cast<size_t>(index)<slots_.size()?slots_[index].target.texture:Texture2D{};
}
void LookThumbnails::Release() {
    for(auto& s:slots_) if(s.target.id) UnloadRenderTexture(s.target);
    clothes_.Release();
    if(dummy_.meshCount) {
        std::set<unsigned> seen;
        for(int i=0;i<dummy_.materialCount;++i) {
            auto t=dummy_.materials[i].maps[MATERIAL_MAP_ALBEDO].texture;
            if(t.id && t.id!=rlGetTextureIdDefault() && seen.insert(t.id).second) UnloadTexture(t);
        }
        UnloadModel(dummy_);
    }
    if(shader_.id) UnloadShader(shader_);
}
