#pragma once
#include "world/Weather.h"
#include "raylib.h"
#include <vector>
#include <map>

namespace wilds {
struct ReflectionArea {
    float weight=0;
    float left=1,right=0,bottom=1,top=0;
    void CoverFrame(){left=bottom=0;right=top=1;}
};
using ReflectionAreas=std::map<float,ReflectionArea>;
struct WeatherLook {
    Vector3 pigment{1,1,1},strike{};
    Vector4 banks{};
    float cloud=0,storm=0,wind=0,flash=0,outdoorView=1;
    static constexpr int MistSide=7, MistSpacing=16;
    // Ground elevation plus tint multiplied by density (the brightest channel is one).
    std::array<Vector4,MistSide*MistSide> mistField{};
    Vector2 mistOrigin{},mistBounds{};
    float mistExposure=0;
    bool islandClouds=false;
    float SolarDimming()const{return .68f*cloud+.24f*storm;}
    Vector4 BoltSource()const{return {strike.x+2.56f,strike.y+17.6f,strike.z,flash>0?224.f:0.f};}
    std::array<Vector4,16> lens{},lensShape{};
};
class WeatherEffects {
public:
    void Reset();
    void Step(const VoxelWorld& w,Camera3D camera,float dt,int puddleRadius,bool mistEnabled=true);
    void Draw(const Camera3D& camera,Shader shader,Texture2D opaqueDepth,Vector3 fog,Vector2 fogRange)const;
    void AddReflectionWeights(const Camera3D& camera,float aspect,ReflectionAreas& areas) const;
    void DrawPuddles(Shader water)const;
    bool HasPuddles()const{return !pools_.empty();}
    bool HasParticles()const{return !particles_.empty()||!splashes_.empty()||look.flash>0||front_.vortex>.01f;}
    bool NeedsDepthCopy()const{return front_.vortex>.01f;}
    WeatherLook look;
    float environmentExposure=1, rainAudio=0,galeAudio=0,vortexAudio=0,thunder=0;
private:
    struct Particle {Vector3 p,v;float size;bool snow;};
    struct Splash {Vector3 p;float age,scale;};
    struct Pool {Vector3 corner;std::array<float,4> water;int edges=0;};
    Vector2 basinOffset_{};
    struct Roof {int x=INT32_MIN,z=0;double expires=-1;uint64_t revision=0;CatchSurface hit{};};
    struct Lens {float x=0,y=0,size=0,age=10,life=1,speed=0,curve=0,length=0,stretch=0;};
    std::array<Roof,64*64> roofs_{};
    struct RoofChunk {int x=INT32_MIN,z=0;uint64_t map=0,light=0,stamp=0;};
    std::array<RoofChunk,64> roofChunks_{};
    std::array<Lens,16> drops_{};
    std::vector<Particle> particles_;
    std::vector<Splash> splashes_;
    struct PoolTile {std::vector<Pool> patches;double sampled=-1;};
    std::map<std::pair<int,int>,PoolTile> poolTiles_;
    std::vector<Pool> pools_;
    int poolRadius_=17;
    void SamplePools(const VoxelWorld& w,int west,int north,PoolTile& tile);
    WeatherFront front_;
    bool waterspout_=false;
    Vector3 funnel_{},lastEye_{};
    float budget_=0,lensBudget_=0,poolTimer_=0,boltAge_=10,soundDelay_=-1;
    unsigned lensIndex_=0;
    int64_t strikeSlot_=-1;
    uint32_t random_=849372,boltSeed_=1;
    double clock_=0,surfaceTime_=0;
    float solarElevation_=0;
    bool initialized_=false;
    float Random();
    CatchSurface Surface(const VoxelWorld& w,float x,float z);
    bool mistCached_=false;
    void UpdateMist(const VoxelWorld& w,Vector3 eye,uint32_t seed);
    void UpdatePools(const VoxelWorld& w,Vector3 eye);
};
}
