#include "render/DragonSpear.h"
#include "render/GoblinRenderer.h"
#include "raymath.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace wilds {
void DragonSpear::Load(){
    const std::filesystem::path folder="assets/models/items/dragon_spear";
    std::ifstream motion(folder/"orbits.txt");
    if(!(motion>>period_)||period_<=0)throw std::runtime_error("Invalid Dragon Spear orbit period");
    shaft_=LoadCreatureMesh(folder/"shaft.mesh");
    core_=LoadCreatureMesh(folder/"group8.mesh");
    const auto bounds=GetMeshBoundingBox(core_);
    center_=Vector3Lerp(bounds.min,bounds.max,.5f);
    for(auto& ring:rings_){
        std::string group;
        if(!(motion>>group>>ring.turns)||!ring.turns)throw std::runtime_error("Missing Dragon Spear ring");
        ring.mesh=LoadCreatureMesh(folder/(group+".mesh"));
    }
    material_=LoadMaterialDefault();
    auto texture=LoadTexture((folder/"dragon_spear.png").string().c_str());
    icon_=LoadTexture((folder/"icon.png").string().c_str());
    if(!texture.id||!icon_.id)throw std::runtime_error("Missing Dragon Spear texture");
    SetTextureFilter(texture,TEXTURE_FILTER_POINT);
    material_.maps[MATERIAL_MAP_ALBEDO].texture=texture;
    glow_=LoadShader(nullptr,"shaders/spear_glow.fs");
}
void DragonSpear::Draw(Shader shader,Matrix pose,float time) const{
    Material mat=material_;mat.shader=shader;
    int on=1,off=0;
    SetShaderValue(shader,GetShaderLocation(shader,"tileAtlas"),&off,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"playerCutout"),&on,SHADER_UNIFORM_INT);
    DrawMesh(shaft_,mat,pose);DrawMesh(core_,mat,pose);
    const auto fromCenter=MatrixTranslate(-center_.x,-center_.y,-center_.z);
    const auto toWorld=MatrixMultiply(MatrixTranslate(center_.x,center_.y,center_.z),pose);
    const float phase=2*PI*std::fmod(time,period_)/period_;
    for(const auto& ring:rings_){
        const auto local=MatrixMultiply(fromCenter,MatrixRotateY(phase*ring.turns));
        DrawMesh(ring.mesh,mat,MatrixMultiply(local,toWorld));
    }
    SetShaderValue(shader,GetShaderLocation(shader,"playerCutout"),&off,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"tileAtlas"),&on,SHADER_UNIFORM_INT);
}
void DragonSpear::DrawGlow(Matrix pose,float time) const{
    Material mat=material_;mat.shader=glow_;
    const float strength=3.f-.3f*std::cos(4*PI*time/period_);
    SetShaderValue(glow_,GetShaderLocation(glow_,"strength"),&strength,SHADER_UNIFORM_FLOAT);
    DrawMesh(core_,mat,pose);
}
void DragonSpear::DrawIcon(Rectangle box) const{
    DrawTexturePro(icon_,{0,0,float(icon_.width),float(icon_.height)},box,{},0,WHITE);
}
void DragonSpear::Release(){
    UnloadMesh(shaft_);UnloadMesh(core_);for(auto& ring:rings_)UnloadMesh(ring.mesh);
    UnloadTexture(material_.maps[MATERIAL_MAP_ALBEDO].texture);MemFree(material_.maps);
    UnloadTexture(icon_);UnloadShader(glow_);
}
}
