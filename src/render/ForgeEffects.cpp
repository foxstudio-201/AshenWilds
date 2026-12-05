#include "render/ForgeEffects.h"
#include "world/VoxelWorld.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace wilds {
namespace {
float unit(uint32_t hash){return float(hash>>8)*(1.f/16777216.f);}
template<class Pixel> Texture2D sprite(int size,Pixel pixel){
    auto img=GenImageColor(size,size,BLANK);
    auto* colors=static_cast<Color*>(img.data);
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        float u=(x+.5f)*2.f/size-1.f,v=(y+.5f)*2.f/size-1.f;
        colors[y*size+x]=pixel(u,v);
    }
    auto texture=LoadTextureFromImage(img);UnloadImage(img);
    SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);
    return texture;
}
void strip(Texture2D texture,Vector3 a,Vector3 b,float widthA,float widthB,Color ca,Color cb,Vector3 eye){
    auto axis=Vector3CrossProduct(Vector3Subtract(b,a),Vector3Subtract(eye,a));
    if(Vector3LengthSqr(axis)<1e-13f)return;
    auto side=Vector3Normalize(axis);
    auto vertex=[](Vector3 p,float u,float v,Color tint){
        rlColor4ub(tint.r,tint.g,tint.b,tint.a);rlTexCoord2f(u,v);rlVertex3f(p.x,p.y,p.z);
    };
    auto s=Vector3Scale(side,widthA),t=Vector3Scale(side,widthB);
    rlSetTexture(texture.id);rlBegin(RL_QUADS);
    vertex(Vector3Add(a,s),0,0,ca);vertex(Vector3Subtract(a,s),0,1,ca);
    vertex(Vector3Subtract(b,t),1,1,cb);vertex(Vector3Add(b,t),1,0,cb);
    rlEnd();
}
}
void ForgeEffects::Load(){
    smokeLayerShader_=LoadShader(nullptr,"shaders/smoke_layer.fs");
    glow_=sprite(64,[](float x,float y){
        float d=x*x+y*y;
        return Fade(WHITE,std::clamp((.60f*std::exp(-d*7.f)+.46f*std::exp(-d*40.f))*std::max(0.f,1.f-d),0.f,1.f));
    });
    ribbon_=sprite(32,[](float,float y){float t=1-std::abs(y);return Fade(WHITE,t*t*(.6f+.4f*t));});
    smoke_=sprite(96,[](float x,float y){
        auto noise=[](float u,float v){
            int i=int(std::floor(u)),j=int(std::floor(v));u-=i;v-=j;
            u=u*u*(3-2*u);v=v*v*(3-2*v);
            auto sample=[](int a,int b){return unit(Hash(a,b,4471));};
            return std::lerp(std::lerp(sample(i,j),sample(i+1,j),u),std::lerp(sample(i,j+1),sample(i+1,j+1),u),v);
        };
        float folds=.57f*noise(3*x+.4f,3*y+1.2f)+.29f*noise(7*x,7*y)+.14f*noise(17*x,17*y);
        float density=std::clamp((.48f+.54f*folds-std::hypot(x,y))*5.0f,0.f,1.f);
        auto shade=static_cast<unsigned char>(150+90*folds-12*y);
        return Fade({shade,shade,shade,255},density*density*(.58f+.42f*folds));
    });
}
void ForgeEffects::Release(){
    if(smokeLayerShader_.id)UnloadShader(smokeLayerShader_);
    smokeLayerShader_={};
    for(auto t:{glow_,ribbon_,smoke_})if(t.id)UnloadTexture(t);
    glow_=ribbon_=smoke_={};
}

namespace {
struct AdditiveParticles{
    AdditiveParticles(){rlDrawRenderBatchActive();rlDisableDepthMask();rlDisableBackfaceCulling();BeginBlendMode(BLEND_ADDITIVE);}
    ~AdditiveParticles(){rlSetTexture(0);rlDrawRenderBatchActive();EndBlendMode();rlEnableBackfaceCulling();rlEnableDepthMask();}
};
}

void ForgeEffects::HotStreak(const Camera3D& camera,Vector3 tail,Vector3 mid,Vector3 head,float width,float heat,float fade) const{
    Color hot=ColorLerp({252,77,17,255},{255,241,172,255},heat);
    Color copper=ColorLerp({188,39,10,255},{255,141,38,255},heat);
    // Two tapering segments follow the curved path. The soft sprite caps the tip at end-on angles.
    strip(ribbon_,tail,mid,width*.07f,width*.76f,Fade(copper,.03f*fade),Fade(copper,.65f*fade),camera.position);
    strip(ribbon_,mid,head,width*.76f,width*.24f,Fade(copper,.65f*fade),Fade(hot,fade),camera.position);
    strip(ribbon_,mid,head,width*.24f,width*.12f,Fade(hot,.42f*fade),Fade(hot,fade),camera.position);
    rlSetTexture(0);
    DrawBillboard(camera,glow_,head,width*3.7f,Fade(copper,.52f*fade));
    DrawBillboard(camera,glow_,head,width*1.5f,Fade(hot,fade));
}

void ForgeEffects::HammerSparks(const Camera3D& camera,Vector3 contact,float age,uint32_t seed,bool perfect) const{
    if(age>=.76f||Vector3DistanceSqr(camera.position,contact)>32*32)return;
    AdditiveParticles particles;
    float strength=perfect?1.f:.74f;
    float flash=std::exp(-age*38.f)*strength;
    if(flash>.01f){
        DrawBillboard(camera,glow_,contact,.32f,Fade({255,113,29,255},.82f*flash));
        DrawBillboard(camera,glow_,contact,.097f,Fade({255,240,192,255},flash));
    }
    for(int i=0;i<(perfect?38:25);++i){
        auto h=Hash(i,1,seed);
        auto rnd=[&](int channel){return unit(Hash(i,channel,h));};
        float t=age-rnd(2)*.026f,life=.23f+.50f*rnd(3);
        if(t<=0||t>=life)continue;
        // Eject small fans to different sides of the hammer face, with a few high splinters.
        float fan=unit(Hash(i%5,21,seed))*2*PI;
        float angle=fan+(rnd(4)-.5f)*1.10f;
        float speed=(.55f+2.7f*rnd(5))*strength;
        float rise=.47f+2.28f*rnd(6);
        auto point=[&](float at){
            float drift=speed*(-std::expm1(-2.1f*at))/2.1f;
            return Vector3{contact.x+drift*std::cos(angle),contact.y+at*(rise-4.9f*at),contact.z+drift*std::sin(angle)};
        };
        auto head=point(t);
        if(head.y<contact.y-.035f)continue;
        float u=t/life,v=std::max(0.f,t-.033f-.058f*rnd(7));
        float fade=(1-u*u)*std::clamp((head.y-contact.y+.035f)*20.f,0.f,1.f);
        HotStreak(camera,point(v),point(std::lerp(v,t,.66f)),head,.004f+.0072f*rnd(8),
                  std::clamp(1.13f-u*.93f-.23f*rnd(9),0.f,1.f),fade);
    }
}

void ForgeEffects::AppendSmoke(std::vector<Puff>& puffs,const Camera3D& camera,Vector3 chimney,Vector3 wind,float daylight,float clock,uint32_t seed) const{
    auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    float sun=std::clamp(daylight,0.f,1.f);
    auto upper=ColorLerp({173,180,198,255},{102,105,112,255},sun);
    auto base=ColorLerp({148,129,119,255},{86,80,79,255},sun);
    constexpr int count=18;
    for(int i=0;i<count;++i){
        float cycle=clock*.36f+i/float(count),age=cycle-std::floor(cycle);
        auto h=Hash(i,int(std::floor(cycle)),seed);
        float phase=unit(h)*2*PI+age*3.4f;
        float drift=age*age*(1.65f-.48f*age),spread=age*(.11f+.23f*unit(Hash(i,4,h)));
        Vector3 at=Vector3Add(chimney,{wind.x*drift+spread*std::cos(phase),
            .04f+3.65f*age,wind.z*drift+spread*std::sin(phase)});
        float size=(.43f+1.66f*age)*(.88f+.24f*unit(Hash(i,7,h)));
        float fade=std::min(1.f,age*18.f)*std::clamp((1.f-age)*3.2f,0.f,1.f);
        auto tint=ColorLerp(base,upper,std::min(1.f,age*2.6f));
        puffs.push_back({at,size,phase*RAD2DEG,Vector3DotProduct(Vector3Subtract(at,camera.position),forward),Fade(tint,.83f*fade)});
    }
}
void ForgeEffects::DrawSmoke(std::vector<Puff>& puffs,const Camera3D& camera,bool layer) const{
    auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    auto up=Vector3Normalize(Vector3CrossProduct(Vector3CrossProduct(forward,camera.up),forward));
    std::sort(puffs.begin(),puffs.end(),[](const Puff& a,const Puff& b){return a.depth>b.depth;});
    rlDrawRenderBatchActive();
    if(layer){BeginShaderMode(smokeLayerShader_);BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);}
    else rlDisableDepthMask();
    for(auto& p:puffs){
        DrawBillboardPro(camera,smoke_,{0,0,float(smoke_.width),float(smoke_.height)},p.at,up,
            {p.size,p.size},{p.size*.5f,p.size*.5f},p.roll,p.tint);
    }
    rlDrawRenderBatchActive();
    if(layer){EndBlendMode();EndShaderMode();}
    else rlEnableDepthMask();
}
void ForgeEffects::KilnEmbers(const Camera3D& camera,Vector3 chimney,Vector3 mouth,Vector3 wind,float clock,uint32_t seed) const{
    AdditiveParticles particles;
    for(int i=0;i<31;++i){
        float cycle=clock*(.48f+.39f*unit(Hash(i,12,seed)))+unit(Hash(i,13,seed));
        int birth=int(std::floor(cycle));
        float age=cycle-birth;
        auto h=Hash(i,birth,seed);
        auto rnd=[&](int channel){return unit(Hash(i,channel,h));};
        if(age>.86f||rnd(2)<.14f)continue;
        bool flue=i%3!=0;
        Vector3 origin=flue?chimney:mouth;
        float angle=rnd(3)*2*PI,radius=.025f+.046f*rnd(4);
        origin.x+=std::cos(angle)*radius;origin.z+=std::sin(angle)*radius;
        float height=(flue?.58f:.19f)*(1.f+1.85f*rnd(5)),eddy=.052f+.14f*rnd(6);
        auto point=[&](float t){
            float spin=t*(2.4f+3.4f*rnd(7))+angle,travel=t*(1.32f-.32f*t);
            return Vector3{origin.x+eddy*travel*std::cos(spin)+wind.x*.34f*t*t,
                origin.y+height*travel,origin.z+eddy*travel*std::sin(spin)+wind.z*.34f*t*t};
        };
        float tail=std::max(0.f,age-.048f-.068f*rnd(8));
        float flicker=.81f+.19f*std::sin(angle+age*(8.f+6.f*rnd(9)));
        float fade=std::min(1.f,age*30.f)*(1.f-std::pow(age/.86f,1.65f))*flicker;
        HotStreak(camera,point(tail),point(std::lerp(tail,age,.62f)),point(age),
                  .009f+.013f*rnd(10),std::clamp(.99f-age*.71f-.25f*rnd(11),0.f,1.f),fade);
    }
}
}
