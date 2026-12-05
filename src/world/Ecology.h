#pragma once
#include "world/VoxelWorld.h"
#include <string_view>
#include <cmath>

namespace wilds {
inline Habitat HabitatFor(std::string_view id){
    auto has=[&](std::string_view part){return id.find(part)!=id.npos;};
    if(has("ocean"))return Habitat::Ocean;
    if(has("river"))return Habitat::River;
    if(has("beach"))return Habitat::Beach;
    if(has("shore"))return Habitat::Rocky;
    if(has("desert")||has("badlands"))return Habitat::Desert;
    if(has("jungle"))return Habitat::Jungle;
    if(has("swamp")||has("lush_caves"))return Habitat::Marsh;
    if(has("taiga")||has("grove")&&!has("cherry"))return Habitat::Taiga;
    if(has("snow")||has("frozen")||has("ice_spikes")||has("jagged"))return Habitat::Alpine;
    if(has("savanna"))return Habitat::Savanna;
    if(has("forest")||has("cherry")||has("pale_garden"))return Habitat::Forest;
    if(has("windswept")||has("peaks"))return Habitat::Rocky;
    if(has("meadow")||has("sunflower"))return Habitat::Meadow;
    if(has("plains"))return Habitat::Plains;
    return Habitat::Barren;
}
inline std::array<unsigned char,3> VegetationTint(Habitat h,bool leaf){
    using H=Habitat;
    switch(h){
    case H::Desert:case H::Savanna:return leaf?std::array<unsigned char,3>{249,207,132}:std::array<unsigned char,3>{255,208,129};
    case H::Jungle:return {172,255,163};
    case H::Marsh:return {170,208,147};
    case H::Taiga:case H::Alpine:return {179,215,235};
    case H::Rocky:return {210,223,198};
    case H::Forest:return {197,242,180};
    case H::Beach:case H::River:case H::Ocean:return {197,236,208};
    case H::Meadow:return {243,254,191};
    default:return {238,245,204};
    }
}
// Sample one shared world-space lattice so both sides of a chunk boundary agree.
template<class HabitatAt>
std::array<unsigned char,3> BlendedVegetation(float x,float z,bool leaves,const HabitatAt& at){
    constexpr int step=4;
    const int gx=int(std::floor(x/step))*step,gz=int(std::floor(z/step))*step;
    const float u=(x-gx)/step,v=(z-gz)/step;
    const auto a=VegetationTint(at(gx,gz),leaves),b=VegetationTint(at(gx+step,gz),leaves);
    const auto c=VegetationTint(at(gx,gz+step),leaves),d=VegetationTint(at(gx+step,gz+step),leaves);
    std::array<unsigned char,3> color{};
    for(int i=0;i<3;++i)color[i]=static_cast<unsigned char>(std::lround((1-v)*(a[i]+u*(b[i]-a[i]))+v*(c[i]+u*(d[i]-c[i]))));
    return color;
}
inline bool PlantSubstrate(Block plant,Block base,bool wet){
    const bool soil=base==Block::Grass||base==Block::Soil;
    const bool sediment=soil||base==RiverClay||base==Block::Mud||base==Block::Gravel||base==Block::Sand;
    if(plant==Block::Pondweed)return wet&&sediment;
    if(plant==Block::Reed)return sediment&&(wet||base==RiverClay||base==Block::Mud);
    if(wet)return false;
    const int kind=PlantIndex(plant);
    if((kind==6||kind==11)&&base==Block::Sand)return true;
    if(kind==11)return base==Block::Gravel||base==Block::Stone||(IsGroundMaterial(base)&&base!=RiverClay)||soil;
    if(kind==13||kind==15)return base==Block::Snow||soil;
    if(kind==14||kind==10||kind==2||kind==5)return soil||base==Block::Mud;
    return soil;
}
inline Block HabitatPlant(Habitat h,uint32_t patch,uint32_t roll){
    using H=Habitat;
    int i=0;
    switch(h){
    case H::Meadow:case H::Plains:i=roll%8==0?1:patch%4==0?9:patch%4==1?12:0;break;
    case H::Forest:i=roll%7==0?1:patch%5==0?2:patch%5==1?7:patch%5==2?5:9;break;
    case H::Jungle:i=patch%4==0?2:patch%4==1?9:8;break;
    case H::Marsh:i=patch%5==0?10:patch%5==1?2:14;break;
    case H::Taiga:i=patch%4==0?15:patch%4==1?2:7;break;
    case H::Alpine:i=patch%3==0?15:13;break;
    case H::Rocky:i=11;break;
    case H::Desert:i=patch%3==0?11:6;break;
    case H::Savanna:i=patch%4==0?12:6;break;
    case H::River:i=14;break;
    default:return Block::Air;
    }
    return PlantBlock(i);
}
inline Cell CactusSupport(Block part){
    constexpr Cell supports[]={{-1,0,0},{0,0,1},{1,0,0},{0,0,-1}};
    return IsCactusArm(part)?supports[int(part)-int(CactusArm)]:Cell{0,-1,0};
}
}
