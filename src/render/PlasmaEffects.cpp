#include "render/PlasmaEffects.h"
#include "render/DragonRenderer.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace wilds {
namespace {
constexpr Color violet{121,43,255,255},lilac{190,116,255,255},core{247,234,255,255};
Vector3 vector(const std::array<float,3>& p){return {p[0],p[1],p[2]};}
float unit(uint32_t h){return float(h>>8)*(1.f/16777216.f);}
float noise(float x,float y){
    int i=int(std::floor(x)),j=int(std::floor(y));
    float u=x-i,v=y-j;u=u*u*(3-2*u);v=v*v*(3-2*v);
    return std::lerp(std::lerp(unit(Hash(i,j,37)),unit(Hash(i+1,j,37)),u),
                     std::lerp(unit(Hash(i,j+1,37)),unit(Hash(i+1,j+1,37)),u),v);
}
template<class Sample> Texture2D sprite(int side,Sample sample){
    auto image=GenImageColor(side,side,BLANK);
    auto* pixels=static_cast<Color*>(image.data);
    for(int y=0;y<side;++y)for(int x=0;x<side;++x)
        pixels[y*side+x]=sample(2*(x+.5f)/side-1,2*(y+.5f)/side-1);
    auto texture=LoadTextureFromImage(image);UnloadImage(image);
    SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);
    return texture;
}
void strip(Texture2D texture,Vector3 a,Vector3 b,float from,float to,Color ca,Color cb,Vector3 eye){
    Vector3 side=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b,a),Vector3Subtract(eye,a)));
    auto vertex=[](Vector3 p,float u,float v,Color color){
        rlColor4ub(color.r,color.g,color.b,color.a);rlTexCoord2f(u,v);rlVertex3f(p.x,p.y,p.z);
    };
    rlSetTexture(texture.id);rlBegin(RL_QUADS);
    vertex(Vector3Add(a,Vector3Scale(side,from)),0,0,ca);vertex(Vector3Subtract(a,Vector3Scale(side,from)),0,1,ca);
    vertex(Vector3Subtract(b,Vector3Scale(side,to)),1,1,cb);vertex(Vector3Add(b,Vector3Scale(side,to)),1,0,cb);
    rlEnd();
}
void basis(Vector3 axis,Vector3& side,Vector3& up){
    side=Vector3Normalize(Vector3CrossProduct(axis,std::abs(axis.y)<.85f?Vector3{0,1,0}:Vector3{1,0,0}));
    up=Vector3CrossProduct(axis,side);
}
Vector3 radial(Vector3 side,Vector3 up,float angle){
    return Vector3Add(Vector3Scale(side,std::cos(angle)),Vector3Scale(up,std::sin(angle)));
}
void crestArcs(const Dragon& d,std::vector<DragonRenderer::CrestTip> tips,Vector3 mouth,Vector3 eye,Texture2D ribbon){
    tips.push_back({mouth,{0,1,0}});
    float charge=d.PlasmaCharge(),size=d.Size();
    float tick=float(std::fmod(d.age,1000.))*19.f;
    int beat=int(tick);
    float length=0,traveled=0;
    for(size_t i=1;i<tips.size();++i)length+=Vector3Distance(tips[i-1].position,tips[i].position);
    float front=charge*length;
    for(size_t i=1;i<tips.size();++i){
        float segment=Vector3Distance(tips[i-1].position,tips[i].position);
        if(traveled>=front)break;
        float visible=std::min(1.f,(front-traveled)/std::max(.0001f,segment));
        float power=std::clamp((front-traveled)/(.18f*size),0.f,1.f);
        traveled+=segment;
        uint32_t seed=Hash(int(i),beat,d.id);
        if(power<=0)continue;
        Vector3 a=tips[i-1].position,b=tips[i].position;
        auto up=Vector3Normalize(Vector3Add(tips[i-1].up,tips[i].up));
        auto side=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b,a),up));
        Vector3 last=a;
        for(int k=1;k<=5;++k){
            float u=std::min(k*.2f,visible),arch=std::sin(PI*u)*size;
            Vector3 point=Vector3Lerp(a,b,u);
            point=Vector3Add(point,Vector3Scale(up,arch*(.06f+.14f*unit(Hash(k,1,seed)))));
            point=Vector3Add(point,Vector3Scale(side,arch*.16f*(unit(Hash(k,2,seed))-.5f)));
            auto halo=Fade({117,73,255,255},power*.91f);
            auto spark=Fade({189,224,255,255},power*(1-.30f*(tick-beat)));
            strip(ribbon,last,point,.067f*size,.061f*size,halo,halo,eye);
            strip(ribbon,last,point,.024f*size,.020f*size,spark,spark,eye);
            if(k==3&&seed%3==0){
                auto fork=Vector3Add(point,Vector3Scale(Vector3Add(up,side),size*.10f));
                strip(ribbon,point,fork,size*.015f,.002f,spark,halo,eye);
            }
            last=point;
            if(u>=visible)break;
        }
    }
}
}
void PlasmaEffects::Load(){
    glow_=sprite(96,[](float x,float y){
        float r=x*x+y*y;
        return Fade(WHITE,std::clamp((std::exp(-r*4.8f)-.009f)*.56f+std::exp(-r*34.f)*.64f,0.f,1.f));
    });
    ribbon_=sprite(32,[](float,float y){float a=1-std::abs(y);return Fade(WHITE,a*a);});
    smoke_=sprite(96,[](float x,float y){
        float r=std::hypot(x,y);
        float n=.62f*noise(x*4+8,y*4+10)+.27f*noise(x*9+7,y*9+4)+.11f*noise(x*20,y*20);
        float thickness=std::clamp((.50f+.44f*n-r)*4.8f,0.f,1.f);
        unsigned char shade=static_cast<unsigned char>(128+100*n-20*y);
        return Fade({shade,shade,shade,255},thickness*thickness*(.5f+.5f*n));
    });
}
void PlasmaEffects::Release(){
    for(auto t:{glow_,ribbon_,smoke_})if(t.id)UnloadTexture(t);
    glow_=ribbon_=smoke_={};Reset();
}
Vector3 PlasmaEffects::Path(const PlasmaBolt& bolt,float distance) const{
    Vector3 start=vector(bolt.origin);
    Vector3 axis=Vector3Normalize(vector(bolt.velocity));
    auto mouth=mouths_.find(bolt.caster);
    Vector3 joint=mouth==mouths_.end()?start:mouth->second.position;
    float correction=std::clamp(1-distance/3.f,0.f,1.f);
    return Vector3Add(Vector3Add(start,Vector3Scale(axis,distance)),Vector3Scale(Vector3Subtract(joint,start),correction*correction));
}
std::array<Vector4,2> PlasmaEffects::Lights(const VoxelWorld& w,DragonRenderer& dragons,Vector3 eye){
    std::array<Vector4,2> sources{};std::array<float,2> ranks{};
    auto offer=[&](Vector3 at,float radius){
        float d2=Vector3DistanceSqr(eye,at);
        if(radius<.35f||d2>130.f*130.f)return;
        float rank=radius*radius/(9.f+d2);
        Vector4 source{at.x,at.y,at.z,radius};
        for(size_t i=0;i<sources.size();++i)if(rank>ranks[i]){
            std::swap(ranks[i],rank);std::swap(sources[i],source);
        }
    };
    for(auto& [id,m]:mouths_)m.active=false;
    for(const auto& d:w.dragons)if(d.chargeTime>0&&Vector3DistanceSqr(eye,{d.x,d.y,d.z})<160.f*160.f){
        auto at=dragons.BreathSocket(d);mouths_[d.id]={at,true};offer(at,std::clamp((d.PlasmaCharge()-.90f)*10.f,0.f,1.f)*(5.2f+6.f*d.heldCharge/Dragon::MaxPlasmaHold));
    }
    auto retain=[&](uint32_t id){auto i=mouths_.find(id);if(i!=mouths_.end())i->second.active=true;};
    for(const auto& bolt:w.plasmaBolts){
        retain(bolt.caster);
        offer(Path(bolt,Vector3Distance(vector(bolt.origin),vector(bolt.position))),(bolt.heavy?9.f:6.8f)+6.f*bolt.power);
    }
    for(const auto& b:w.plasmaBursts){
        if(b.age<.24f)retain(b.incoming.caster);
        if(b.age<.78f){
            auto center=Vector3Add({b.x,b.y,b.z},Vector3Scale(vector(b.normal),.65f));
            offer(center,(3.f+b.radius*3.8f)*std::exp(-3.8f*b.age));
        }
    }
    std::erase_if(mouths_,[](const auto& m){return !m.second.active;});
    return sources;
}
void PlasmaEffects::Trail(const PlasmaBolt& bolt,const Camera3D& camera,float age,float time) const{
    float distance=Vector3Distance(vector(bolt.position),vector(bolt.origin));
    float fade=std::clamp(1-age/.20f,0.f,1.f);
    float width=(bolt.heavy?.45f:.32f)*(1.f+2.1f*bolt.power),len=std::min(distance,(bolt.heavy?6.2f:5.f)*fade);
    Vector3 side,up;basis(Vector3Normalize(vector(bolt.velocity)),side,up);
    auto strand=[&](float t,int lane){
        float at=distance-len*t;
        auto center=Path(bolt,at);
        float angle=at*3.6f-time*13.f+lane*PI;
        return Vector3Add(center,Vector3Scale(radial(side,up,angle),width*.70f*std::sin(PI*t)));
    };
    for(int i=0;i<14&&len>.01f;++i){
        float u=i/14.f,v=(i+1)/14.f;
        auto a=Path(bolt,distance-len*u),b=Path(bolt,distance-len*v);
        strip(ribbon_,a,b,width*2.1f*(1-u),width*2.1f*(1-v),Fade(violet,.85f*fade*(1-u)),Fade(violet,.85f*fade*(1-v)),camera.position);
        strip(ribbon_,a,b,width*.63f*(1-u),width*.63f*(1-v),Fade(core,fade*(1-u)),Fade(lilac,fade*(1-v)),camera.position);
        for(int lane=0;lane<2;++lane)
            strip(ribbon_,strand(u,lane),strand(v,lane),width*.20f*(1-u),width*.20f*(1-v),Fade(lilac,fade*(1-u)),Fade(violet,fade*(1-v)),camera.position);
    }
    rlSetTexture(0);
    if(age==0){
        auto head=Path(bolt,distance);
        DrawBillboard(camera,glow_,head,width*8.4f,violet);
        DrawBillboard(camera,glow_,head,width*3.8f,lilac);
        DrawBillboard(camera,glow_,head,width*1.9f,core);
    }
}
void PlasmaEffects::Draw(const VoxelWorld& w,const DragonRenderer& dragons,const Camera3D& camera,float time) const{
    if(mouths_.empty()&&w.plasmaBolts.empty()&&w.plasmaBursts.empty())return;
    auto visible=[&](Vector3 p){return Vector3DistanceSqr(camera.position,p)<155.f*155.f;};
    struct Puff{Vector3 at;float size,roll,distance;Color color;};
    std::vector<Puff> smoke;
    for(const auto& b:w.plasmaBursts){
        Vector3 center{b.x,b.y,b.z};
        if(!visible(center))continue;
        for(int i=0;i<19;++i){
            auto h=Hash(i,41,b.seed);
            float t=b.age-.06f-.30f*unit(h),life=1.15f+.89f*unit(Hash(i,43,h));
            if(t<=0||t>=life)continue;
            float u=t/life,angle=i*2.4f+unit(h),spread=b.radius*(.14f+.80f*unit(Hash(i,42,h)))*(1-std::exp(-3*t));
            Vector3 at{b.x+std::cos(angle)*spread+.48f*t,b.y+.18f+t*(.78f+1.5f*unit(h)),b.z+std::sin(angle)*spread+.28f*t};
            float size=b.radius*(.36f+.3f*unit(h)+.88f*u);
            Color color=ColorLerp({174,125,202,255},{98,93,106,255},std::min(1.f,t*2.2f));
            float alpha=.77f*std::min(1.f,t*12.f)*(1-u*u);
            smoke.push_back({at,size,unit(h)*360+22*t,Vector3DistanceSqr(camera.position,at),Fade(color,alpha)});
        }
    }
    rlDrawRenderBatchActive();rlDisableDepthMask();rlDisableBackfaceCulling();
    std::sort(smoke.begin(),smoke.end(),[](const Puff& a,const Puff& b){return a.distance>b.distance;});
    auto facing=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    auto cameraUp=Vector3Normalize(Vector3CrossProduct(Vector3CrossProduct(facing,camera.up),facing));
    for(const auto& puff:smoke){
        DrawBillboardPro(camera,smoke_,{0,0,float(smoke_.width),float(smoke_.height)},puff.at,cameraUp,
                         {puff.size,puff.size},{puff.size*.5f,puff.size*.5f},puff.roll,puff.color);
    }
    rlDrawRenderBatchActive();BeginBlendMode(BLEND_ADDITIVE);
    for(const auto& d:w.dragons)if(d.chargeTime>0){
        auto found=mouths_.find(d.id);if(found==mouths_.end())continue;
        auto at=found->second.position;float charge=d.PlasmaCharge();
        if(d.breed==NightFury)crestArcs(d,dragons.Crest(d),at,camera.position,ribbon_);
        charge=std::clamp((charge-.90f)/.10f,0.f,1.f);
        if(charge<=0)continue;
        float size=(.12f+charge*(d.heavyBlast?1.7f:1.2f))*(1.f+1.65f*d.heldCharge/Dragon::MaxPlasmaHold);
        for(int i=0;i<8;++i){
            float u=std::fmod(time*2.8f+i*.137f,1.f),a=i*2.4f+u*.9f;
            Vector3 dir{std::cos(a),.6f*std::sin(a*2.13f),std::sin(a)};
            auto start=Vector3Add(at,Vector3Scale(dir,(1-u)*size*.79f));
            auto end=Vector3Lerp(start,at,.34f);
            strip(ribbon_,start,end,.016f,.042f,Fade(violet,charge*.55f),Fade(lilac,charge),camera.position);
        }
        rlSetTexture(0);
        DrawBillboard(camera,glow_,at,size*1.9f,violet);DrawBillboard(camera,glow_,at,size*.65f,core);
    }
    for(const auto& bolt:w.plasmaBolts)if(visible(vector(bolt.position)))Trail(bolt,camera,0,time);
    for(const auto& b:w.plasmaBursts){
        Vector3 center=Vector3Add({b.x,b.y,b.z},Vector3Scale(vector(b.normal),.12f));
        if(b.age>=.78f||!visible(center))continue;
        if(b.age<.20f)Trail(b.incoming,camera,b.age,time);
        float t=b.age/.78f,expansion=1-std::pow(1-t,3.f),flash=std::exp(-8.f*b.age);
        float r=b.radius*(.12f+expansion*1.3f);
        Vector3 side,up;basis(vector(b.normal),side,up);
        for(int i=0;i<48;++i){
            auto ring=[&](int j){
                float a=j*(2*PI/48),ripples=1+.035f*std::sin(a*5+unit(b.seed)*6);
                return Vector3Add(center,Vector3Scale(radial(side,up,a),r*ripples));
            };
            strip(ribbon_,ring(i),ring(i+1),b.radius*.085f*(1-t),b.radius*.085f*(1-t),
                  Fade(lilac,(1-t)*(1-t)),Fade(lilac,(1-t)*(1-t)),camera.position);
        }
        for(int j=0;j<28;++j){
            auto h=Hash(j,27,b.seed);
            float angle=j*2.39996f,launch=.3f+unit(h)*.8f;
            auto velocity=Vector3Scale({std::cos(angle),launch,std::sin(angle)},b.radius*(1.5f+unit(Hash(j,31,h))*2));
            auto spark=[&](float age){auto v=Vector3Add(center,Vector3Scale(velocity,age));v.y-=4.3f*age*age;return v;};
            float last=std::max(0.f,b.age-.060f);
            strip(ribbon_,spark(last),spark(b.age),.012f,.056f*(1-t),Fade(violet,.4f*(1-t)),Fade(core,1-t),camera.position);
        }
        rlSetTexture(0);
        DrawBillboard(camera,glow_,center,b.radius*(2.6f+2.2f*expansion),Fade(violet,flash));
        DrawBillboard(camera,glow_,center,b.radius*2.f,Fade(lilac,flash));
        DrawBillboard(camera,glow_,center,b.radius*1.15f,Fade(core,flash));
    }
    rlDrawRenderBatchActive();EndBlendMode();rlEnableBackfaceCulling();rlEnableDepthMask();
}
}
