#pragma once
#include "world/VoxelWorld.h"

namespace wilds {
struct WeatherFront {
    float cloud=0, precipitation=0, storm=0, wind=0, vortex=0;
    float centerX=0,centerZ=0;
    int grade=0;
};
struct CatchSurface {float y;Block type;};
WeatherFront FrontAt(int64_t seed,double x,double z,double seconds,float season);
float SnowFraction(Habitat biome,float altitude,bool modern);
inline constexpr const char* SeasonNames[]={"Spring","Summer","Autumn","Winter"};
float SpringBloom(float phase);
std::array<float,3> SeasonPigment(float phase);
struct LocalClimate {float celsius,snow;};
LocalClimate ClimateAt(const VoxelWorld& world,float x,float y,float z,const WeatherFront& front);
float RainReserve(int64_t seed,double x,double z,double seconds,float season);
std::array<float,3> SkyPigment(Habitat biome);
}
