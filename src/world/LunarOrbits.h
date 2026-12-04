#pragma once
#include "world/Atmosphere.h"
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace wilds::eaturm {
inline constexpr float radius=8200.f;
inline constexpr float chartAltitude=atmosphere::vacuum;
inline constexpr float orbitUnit=600000.f;
inline constexpr int home=4;
inline constexpr double yearDays=32.,tau=6.283185307179586;
struct Orbit {
    float radius,phase,inclination,size,tilt;
    int moons;
    const char* name;
    const char* texture;
};
inline constexpr std::array<Orbit,6> planets{{
    {2.8f,2.20f,.05f,.31f,.12f,0,"Cinder","assets/textures/decrus/cinder_base.png"},
    {4.9f,-1.20f,-.09f,.62f,.24f,1,"Ochre","assets/textures/decrus/ochre_base.png"},
    {7.1f,-.09f,.04f,.74f,-.19f,0,"Rime","assets/textures/decrus/rime_base.png"},
    {9.4f,2.81f,.09f,1.18f,.21f,3,"Giant","assets/textures/decrus/giant_base.png"},
    {12.f,.79f,-.04f,1.02f,-.23f,2,"Eaturm-12","assets/textures/decrus/eaturm-12_base.png"},
    {15.f,-2.69f,.08f,.97f,.17f,0,"Vesper","assets/textures/decrus/vesper_base.png"}
}};
inline Vector3 onOrbit(const Orbit& o,double angle){
    const float z=o.radius*float(std::sin(angle));
    return {o.radius*float(std::cos(angle)),z*std::sin(o.inclination),z*std::cos(o.inclination)};
}
inline Vector3 planetPosition(size_t i,double days){
    const auto& o=planets[i];
    const double period=yearDays*std::pow(o.radius/planets[home].radius,1.5);
    return Vector3Scale(onOrbit(o,o.phase+tau*std::remainder(days,period)/period),orbitUnit);
}
inline Vector3 binaryPosition(int i,double days){
    const double a=-.24+tau*std::remainder(days,1.5)/1.5;
    const Vector3 axis{float(std::cos(a)),float(.12*std::sin(a)),float(std::sin(a)*std::sqrt(1.-.12*.12))};
    return Vector3Scale(axis,(i?1.04f:-.74f)*orbitUnit);
}
inline constexpr float starRadii[]={.38f*orbitUnit,.23f*orbitUnit};
inline double spinAngle(double days){
    // One extra sidereal turn per revolution gives one solar day per game day.
    return tau*(std::remainder(days,1.)+std::remainder(days,yearDays)/yearDays);
}
struct Moon {
    float distance,radius,periodDays,inclination,node,phase;
    int satelliteModel;
    const char* texture;
};
// Both periods divide the saved 32-day calendar. The outer moon travels
// about 1.59 times farther from the planet and takes twice as long to orbit.
inline constexpr std::array<Moon,2> moons{{
    {29000.f,1475.f,4.f,.19f,.15f,-.63f,9,"assets/textures/decrus/satellite-b_base.png"},
    {46035.f,760.f,8.f,.34f,.66f,-.49f,10,"assets/textures/decrus/satellite-c_base.png"}
}};
inline Vector3 orbitPoint(const Moon& m,double angle){
    float x=m.distance*float(std::cos(angle)),z=m.distance*float(std::sin(angle));
    float plane=z*std::cos(m.inclination);
    return {x*std::cos(m.node)-plane*std::sin(m.node),z*std::sin(m.inclination),
            x*std::sin(m.node)+plane*std::cos(m.node)};
}
inline Vector3 moonPosition(const Moon& m,double days){
    return orbitPoint(m,m.phase+2.*PI*std::remainder(days,double(m.periodDays))/m.periodDays);
}
struct SurfaceFrame {
    Vector3 east,up,south;
    Vector3 local(Vector3 v)const{return {Vector3DotProduct(v,east),Vector3DotProduct(v,up),Vector3DotProduct(v,south)};}
};
inline SurfaceFrame surfaceFrame(float x,float z,double days){
    const double lon=2.53+double(x)/radius+spinAngle(days);
    const double lat=.42-double(z)/radius;
    Vector3 east{float(-std::sin(lon)),0,float(std::cos(lon))};
    Vector3 up{float(std::cos(lon)*std::cos(lat)),float(std::sin(lat)),float(std::sin(lon)*std::cos(lat))};
    return {east,up,Vector3CrossProduct(up,east)};
}
inline Vector3 observer(Vector3 eye,const SurfaceFrame& frame){return Vector3Scale(frame.up,radius+eye.y);}
inline Vector3 toPrimary(double days){return Vector3Subtract(binaryPosition(0,days),planetPosition(home,days));}
inline Vector3 solarDirection(Vector3 eye,double days){
    const auto frame=surfaceFrame(eye.x,eye.z,days);
    return frame.local(Vector3Normalize(Vector3Subtract(toPrimary(days),observer(eye,frame))));
}
inline int localSolarMinutes(Vector3 eye,double days){
    const auto frame=surfaceFrame(eye.x,eye.z,days);
    const auto offset=Vector3Subtract(toPrimary(days),observer(eye,frame));
    const double hourAngle=std::remainder(std::atan2(frame.up.z,frame.up.x)-std::atan2(offset.z,offset.x),tau);
    return (int(std::floor(720.+hourAngle*(1440./tau)))+1440)%1440;
}
// Fraction of a finite stellar disc visible past the planet from a point on the moon.
inline float solarTransmission(Vector3 point,Vector3 star){
    const auto ray=Vector3Subtract(star,point);
    const float distance=Vector3Length(ray);
    const float behind=-Vector3DotProduct(point,Vector3Scale(ray,1.f/distance));
    if(behind<=0||behind>=distance)return 1.f;
    const float miss=Vector3Length(Vector3CrossProduct(point,Vector3Scale(ray,1.f/distance)));
    const float penumbra=std::max(1.f,starRadii[0]*behind/distance);
    const float t=std::clamp(.5f+.5f*(miss-radius)/penumbra,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
inline float reflectedPhase(float cosine){
    const float c=std::clamp(cosine,-1.f,1.f),a=std::acos(c);
    return std::clamp((std::sin(a)+(float(PI)-a)*c)/float(PI),0.f,1.f);
}
struct MoonSky {
    std::array<Vector4,moons.size()> bodies;
    std::array<Vector4,moons.size()> poles{};
    Vector3 toInner;
    float innerVisibility;
    std::array<float,2> aboveLimb{};
    std::array<float,2> moonlight{};
    std::array<Vector4,2> stars{};
    std::array<Vector4,6> planetsFromEye{};
};
inline MoonSky moonSky(Vector3 eye,double days){
    MoonSky sky{};
    const auto frame=surfaceFrame(eye.x,eye.z,days);
    const auto eyeInOrbit=observer(eye,frame);
    const auto homeCenter=planetPosition(home,days);
    const auto star=Vector3Subtract(binaryPosition(0,days),homeCenter);
    const float horizon=-std::acos(radius/(radius+std::max(0.f,eye.y)));
    for(int i=0;i<2;++i){
        const auto center=frame.local(Vector3Subtract(binaryPosition(i,days),homeCenter));
        sky.stars[i]={center.x,center.y,center.z,starRadii[i]};
    }
    for(size_t i=0;i<planets.size();++i){
        const auto p=frame.local(Vector3Subtract(Vector3Subtract(planetPosition(i,days),homeCenter),eyeInOrbit));
        sky.planetsFromEye[i]={p.x,p.y,p.z,planets[i].size*radius/planets[home].size};
    }
    for(size_t i=0;i<moons.size();++i){
        const auto moon=moonPosition(moons[i],days);
        const auto view=Vector3Normalize(Vector3Subtract(eyeInOrbit,moon));
        const auto light=Vector3Normalize(Vector3Subtract(star,moon));
        // Average the finite moon disc as a shadow moves across it.
        const auto across=Vector3Normalize(Vector3CrossProduct(light,{0,1,0}));
        const auto vertical=Vector3CrossProduct(light,across);
        float transmission=solarTransmission(moon,star)*2.f;
        for(int k=0;k<8;++k){
            const float angle=k*(PI/4.f);
            const auto sample=Vector3Add(Vector3Scale(across,std::cos(angle)),Vector3Scale(vertical,std::sin(angle)));
            transmission+=solarTransmission(Vector3Add(moon,Vector3Scale(sample,moons[i].radius*.70f)),star);
        }
        const float distance=std::max(moons[i].radius,Vector3Distance(eyeInOrbit,moon));
        const float apparent=moons[i].radius/distance*(moons[0].distance/moons[0].radius);
        sky.moonlight[i]=reflectedPhase(Vector3DotProduct(view,light))*(transmission*.1f)*apparent*apparent;
        const auto& m=moons[i];
        const auto pole=frame.local({std::sin(m.node)*std::sin(m.inclination),std::cos(m.inclination),-std::cos(m.node)*std::sin(m.inclination)});
        sky.poles[i]={pole.x,pole.y,pole.z,0};
        const auto center=frame.local(moon);
        const float elevation=std::asin(std::clamp(-Vector3DotProduct(view,frame.up),-1.f,1.f));
        const float halfDisk=std::asin(moons[i].radius/distance);
        const float t=std::clamp(.5f+.5f*(elevation-horizon)/halfDisk,0.f,1.f);
        sky.aboveLimb[i]=t*t*(3.f-2.f*t);
        sky.bodies[i]={center.x,center.y,center.z,moons[i].radius};
    }
    const auto inner=sky.bodies.front();
    const Vector3 offset{inner.x,inner.y-(radius+eye.y),inner.z};
    sky.toInner=Vector3Normalize(offset);
    sky.innerVisibility=sky.aboveLimb[0];
    return sky;
}
// Orthographic chart in a fixed frame around the planet.
inline Vector2 chartPoint(Vector3 p){return {p.x,.69f*p.z-.724f*p.y};}
}
