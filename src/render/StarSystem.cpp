#include "render/StarSystem.h"
#include "render/Genesis.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>

namespace wilds {
namespace {
struct Orbit {
    float radius, phase, inclination, size, tilt;
    int moons;
};
constexpr std::array<Orbit,6> orbits{{
    {2.8f,2.20f,.05f,.31f,.12f,0}, {4.9f,-1.20f,-.09f,.62f,.24f,1},
    {7.1f,-.09f,.04f,.74f,-.19f,0}, {9.4f,2.81f,.09f,1.18f,.21f,3},
    {12.f,.79f,-.04f,1.02f,-.23f,2}, {15.f,-2.69f,.08f,.97f,.17f,0}
}};
constexpr std::array<const char*,11> names{{"primary","companion","cinder","ochre","rime","giant","eaturm-12","vesper","satellite-a","satellite-b","satellite-c"}};

float ease(float t){
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}
Vector3 onOrbit(const Orbit& o,float angle){
    float z=o.radius*std::sin(angle);
    return {o.radius*std::cos(angle),z*std::sin(o.inclination),z*std::cos(o.inclination)};
}
Vector3 planetPosition(int i,float time){
    const auto& o=orbits[i];
    float speed=.46f*std::pow(orbits[0].radius/o.radius,1.5f);
    return onOrbit(o,o.phase+(time-genesis::Rebirth)*speed);
}
const Vector3 entryNormal=Vector3Normalize({-.78f,.41f,.55f});
Vector3 route(float progress){
    float t=std::clamp(progress,0.f,1.f);
    auto planet=planetPosition(4,std::lerp(genesis::Launch,genesis::Landing,t));
    auto end=Vector3Add(planet,Vector3Scale(entryNormal,.89f));
    const Vector3 a{17.1f,1.4f,10.2f},b{14.2f,4.3f,13.2f};
    auto c=Vector3Add(end,{-3.5f,2.15f,2.5f});
    auto ab=Vector3Lerp(a,b,t),bc=Vector3Lerp(b,c,t),cd=Vector3Lerp(c,end,t);
    return Vector3Lerp(Vector3Lerp(ab,bc,t),Vector3Lerp(bc,cd,t),t);
}
void drawTraveler(const Camera3D& camera,Texture2D glow,float progress){
    float opacity=ease(progress/.07f)*(1-ease((progress-.98f)/.02f));
    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    constexpr int steps=35;
    struct RibbonPoint { Vector3 position; Color color; };
    constexpr std::array<float,7> offsets{-1.f,-.48f,-.14f,0.f,.14f,.48f,1.f};
    constexpr std::array<Color,7> plume{{
        {171,99,60,0},{255,155,81,27},{255,214,150,107},{255,246,218,205},
        {255,214,150,107},{255,155,81,27},{171,99,60,0}
    }};
    std::array<RibbonPoint,7> previous{};
    rlBegin(RL_TRIANGLES);
    for(int i=0;i<=steps;++i){
        float age=float(i)/steps,t=std::max(0.f,progress-age*.16f);
        auto p=route(t),toEye=Vector3Subtract(camera.position,p);
        auto tangent=Vector3Subtract(route(t+.002f),route(t-.002f));
        auto side=Vector3Normalize(Vector3CrossProduct(tangent,toEye));
        float width=std::min(.083f,Vector3Length(toEye)*.008f)*(1-age*.72f);
        float alpha=opacity*(1-age)*(1-age)*ease((1-t)/.018f);
        std::array<RibbonPoint,7> row;
        for(size_t j=0;j<row.size();++j){
            row[j]={Vector3Add(p,Vector3Scale(side,offsets[j]*width)),plume[j]};
            row[j].color.a=static_cast<unsigned char>(plume[j].a*alpha);
            if(!i || !j)continue;
            for(auto vertex:{previous[j-1],previous[j],row[j],previous[j-1],row[j],row[j-1]}){
                auto c=vertex.color;rlColor4ub(c.r,c.g,c.b,c.a);
                rlVertex3f(vertex.position.x,vertex.position.y,vertex.position.z);
            }
        }
        previous=row;
    }
    rlEnd();
    for(int i=0;i<20;++i){
        float age=std::fmod(float(i)*.137f+progress*.73f,1.f);
        auto p=route(progress-age*.14f);
        p.x+=std::sin(i*16.9f)*.15f*age;p.y+=std::cos(i*7.7f)*.13f*age;
        DrawBillboard(camera,glow,p,.033f*(1-age*.45f),Fade(WHITE,opacity*(1-age)));
    }
    auto head=route(progress);
    float diameter=std::min(.91f,.145f*Vector3Distance(head,camera.position));
    DrawBillboard(camera,glow,head,diameter,Fade(WHITE,opacity));
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    EndBlendMode();
}
void scalar(Shader shader,const char* name,float value){
    SetShaderValue(shader,GetShaderLocation(shader,name),&value,SHADER_UNIFORM_FLOAT);
}
void vector(Shader shader,const char* name,Vector3 value){
    SetShaderValue(shader,GetShaderLocation(shader,name),&value,SHADER_UNIFORM_VEC3);
}
}
void StarSystem::Load(){
    sky_=LoadShader(nullptr,"shaders/decrus.fs");
    surface_=LoadShader("shaders/planet.vs","shaders/planet.fs");
    if(sky_.id==rlGetShaderIdDefault() || surface_.id==rlGetShaderIdDefault())
        throw std::runtime_error("Unable to load Decrus-024 shaders");
    surface_.locs[SHADER_LOC_MATRIX_MODEL]=GetShaderLocation(surface_,"matModel");
    surface_.locs[SHADER_LOC_MAP_ROUGHNESS]=GetShaderLocation(surface_,"metalRough");
    for(size_t i=0;i<names.size();++i){
        std::string path="assets/models/decrus/"+std::string(names[i])+".glb";
        if(!FileExists(path.c_str()))throw std::runtime_error("Missing "+path);
        auto& model=bodies_[i];
        model=LoadModel(path.c_str());
        for(int j=0;j<model.materialCount;++j){
            auto& material=model.materials[j];
            material.shader=surface_;
            for(auto map:{MATERIAL_MAP_ALBEDO,MATERIAL_MAP_ROUGHNESS}){
                auto& tex=material.maps[map].texture;
                if(!tex.id||tex.id==rlGetTextureIdDefault())continue;
                GenTextureMipmaps(&tex);
                rlTextureParameters(tex.id,RL_TEXTURE_MIN_FILTER,RL_TEXTURE_FILTER_MIP_NEAREST);
                rlTextureParameters(tex.id,RL_TEXTURE_MAG_FILTER,RL_TEXTURE_FILTER_NEAREST);
            }
        }
    }
}
void StarSystem::Release(){
    if(!sky_.id)return;
    std::set<unsigned> freed;
    for(auto& model:bodies_){
        for(int j=0;j<model.materialCount;++j){
            for(auto type:{MATERIAL_MAP_ALBEDO,MATERIAL_MAP_ROUGHNESS,MATERIAL_MAP_EMISSION}){
                auto tex=model.materials[j].maps[type].texture;
                if(tex.id && tex.id!=rlGetTextureIdDefault() && freed.insert(tex.id).second)UnloadTexture(tex);
            }
        }
        UnloadModel(model);model={};
    }
    UnloadShader(surface_);UnloadShader(sky_);surface_={};sky_={};
}
void StarSystem::Body(int index,Vector3 p,float scale,float spin,float tilt){
    const auto& model=bodies_[index];
    auto axis=MatrixMultiply(MatrixRotateY(spin),MatrixRotateZ(tilt));
    auto transform=MatrixMultiply(MatrixMultiply(MatrixScale(scale,scale,scale),axis),MatrixTranslate(p.x,p.y,p.z));
    int glow=index<2?index+1:0;
    SetShaderValue(surface_,GetShaderLocation(surface_,"glowing"),&glow,SHADER_UNIFORM_INT);
    int ringed=index==7;
    SetShaderValue(surface_,GetShaderLocation(surface_,"ringedPlanet"),&ringed,SHADER_UNIFORM_INT);
    for(int m=0;m<model.meshCount;++m){
        DrawMesh(model.meshes[m],model.materials[model.meshMaterial[m]],transform);
    }
}
void StarSystem::Draw(float time,uint32_t seed,bool returning,int width,int height,Texture2D glow){
    using namespace genesis;
    if(!returning && time>=Speech){ClearBackground(BLACK);return;}
    if(!sky_.id)Load();
    bool system=returning||time>=Rebirth;
    float hole=ease((time-Capture)/1.05f)*(1-ease((time-Galaxy-.5f)/1.45f));
    scalar(sky_,"time",time);
    scalar(sky_,"explosionAge",time-Impact);
    scalar(sky_,"hole",hole);
    scalar(sky_,"galaxy",ease((time-Galaxy)/1.85f));
    scalar(sky_,"systemView",system?1.f:0.f);
    scalar(sky_,"skySeed",float(seed%97)*.031f);
    Vector2 resolution{float(width),float(height)};
    SetShaderValue(sky_,GetShaderLocation(sky_,"resolution"),&resolution,SHADER_UNIFORM_VEC2);
    auto background=[&](){BeginShaderMode(sky_);DrawRectangle(0,0,width,height,WHITE);EndShaderMode();};
    if(system){
        float t=returning?Rebirth+time:time, binaryAngle=(t-Rebirth)*.30f-.24f;
        Vector3 axis{std::cos(binaryAngle),.12f*std::sin(binaryAngle),std::sin(binaryAngle)};
        Vector3 sunA=Vector3Scale(axis,-.74f),sunB=Vector3Scale(axis,1.04f);
        float progress=std::clamp((t-Launch)/(Landing-Launch),0.f,1.f);
        auto earth=planetPosition(4,t);
        float fit=std::max(1.f,1.68f*height/width);
        auto wide=Vector3Scale({0,15.1f,27.8f},fit);
        auto close=Vector3Add(earth,Vector3Scale(entryNormal,1.37f));
        Vector3 aim=Vector3Lerp({},Vector3Add(earth,Vector3Scale(entryNormal,.64f*ease((progress-.72f)/.28f))),ease(progress/.78f));
        Camera3D camera{Vector3Lerp(wide,close,ease(progress)),aim,{0,1,0},40,CAMERA_PERSPECTIVE};
        if(returning){
            camera.position=Vector3Add(earth,Vector3Scale(entryNormal,4.35f));
            camera.target=earth;
        }
        auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        auto right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
        auto up=Vector3CrossProduct(right,forward);
        vector(sky_,"forward",forward);vector(sky_,"right",right);vector(sky_,"up",up);
        background();
        vector(surface_,"starA",sunA);vector(surface_,"starB",sunB);vector(surface_,"eye",camera.position);
        BeginMode3D(camera);
        if(!returning && progress<.73f){
            float alpha=.29f*(1-ease(progress/.73f));
            for(const auto& orbit:orbits){
                auto last=onOrbit(orbit,0);
                for(int j=1;j<=160;++j){
                    auto next=onOrbit(orbit,float(j)*2.f*PI/160);
                    DrawLine3D(last,next,Fade({126,146,182,255},alpha));
                    last=next;
                }
            }
        }
        rlDrawRenderBatchActive();
        Body(0,sunA,.78f,t*.18f,.16f);
        Body(1,sunB,.53f,-t*.29f,-.11f);
        for(int i=0;i<6;++i){
            if(returning && i!=4)continue;
            const auto& o=orbits[i];
            auto p=planetPosition(i,t);
            if(i==5)rlDisableBackfaceCulling();
            Body(i+2,p,o.size,t*(.14f+.017f*i)+float(i)*1.73f,o.tilt);
            if(i==5)rlEnableBackfaceCulling();
            for(int m=0;m<o.moons;++m){
                float angle=(t-Rebirth)*(.83f-.14f*m)+i*.93f+m*2.1f;
                float radius=o.size+.42f+m*.30f;
                Vector3 offset{radius*std::cos(angle),radius*std::sin(angle)*(.19f+.15f*m),radius*std::sin(angle)};
                Body(8+(m+i)%3,Vector3Add(p,offset),.14f+.041f*m,t*.53f+m,.36f);
            }
        }
        BeginBlendMode(BLEND_ADDITIVE);rlDisableDepthMask();
        for(int i=0;i<2;++i){
            auto sun=i?sunB:sunA;
            auto front=Vector3Normalize(Vector3Subtract(camera.position,sun));
            auto center=Vector3Add(sun,Vector3Scale(front,i?.55f:.80f));
            DrawBillboard(camera,glow,center,i?3.25f:4.8f,i?Color{158,206,255,205}:Color{255,213,136,225});
        }
        rlDrawRenderBatchActive();rlEnableDepthMask();EndBlendMode();
        if(!returning && t>=Launch && t<=Landing)drawTraveler(camera,glow,progress);
        EndMode3D();
    }else background();
    if(returning)return;
    float flash=ease((time-Rebirth+1.10f)/1.10f)*(1-ease((time-Rebirth-.08f)/.92f));
    if(flash>.001f)DrawRectangle(0,0,width,height,Fade({255,251,241,255},flash));
    if(time<.68f)DrawRectangle(0,0,width,height,Fade(BLACK,1-ease(time/.68f)));
    if(time>Landing-.63f){
        DrawRectangle(0,0,width,height,Fade({255,244,217,255},ease((time-Landing+.63f)/1.05f)));
        DrawRectangle(0,0,width,height,Fade(BLACK,ease((time-Landing-.48f)/(Speech-Landing-.48f))));
    }
}
}
