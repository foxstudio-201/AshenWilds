#ifdef NDEBUG
#undef NDEBUG
#endif
#include "world/VoxelLighting.h"
#include "world/VoxelWorld.h"
#include <cassert>
#include <deque>
#include <cstdint>
#include <random>
#include <unordered_map>

int main(){
    std::mt19937 rng(0xA53E);
    for(int i=0;i<250000;++i){
        const auto a=static_cast<wilds::voxel_light::Packed>(rng());
        const auto b=static_cast<wilds::voxel_light::Packed>(rng());
        auto maximum=wilds::voxel_light::maximum(a,b);
        auto decrement=wilds::voxel_light::decrement(a);
        for(int lane=0;lane<8;++lane){
            const int av=(a>>(lane*4))&15,bv=(b>>(lane*4))&15;
            assert(int((maximum>>(lane*4))&15)==(av>bv?av:bv));
            assert(int((decrement>>(lane*4))&15)==(av?av-1:0));
        }
    }
    using namespace wilds;
    constexpr int width=7,height=5,depth=5;
    constexpr Cell directions[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    auto key=[](Cell p){return int64_t((p.y*depth+p.z)*width+p.x);};
    auto flood=[&](bool doorway){
        std::unordered_map<int64_t,voxel_light::Packed> field;
        std::deque<Cell> wave;Cell source{1,2,2};field.emplace(key(source),voxel_light::pack(8,8,8,15));wave.push_back(source);
        auto passable=[&](Cell p){
            if(p.x<0||p.x>=width||p.y<0||p.y>=height||p.z<0||p.z>=depth)return false;
            return p.x!=3||(doorway&&p.y==2&&p.z==2);
        };
        voxel_light::propagate(field,wave,key,passable,[&](Cell p,int i){auto d=directions[i];return Cell{p.x+d.x,p.y+d.y,p.z+d.z};});
        return field;
    };
    const auto sealed=flood(false);assert(!sealed.contains(key({5,2,2})));
    const auto open=flood(true);assert(open.contains(key({5,2,2})));
    assert(voxel_light::lane(open.at(key({5,2,2})),3)==11);
    for(int lane=0;lane<3;++lane)assert(voxel_light::lane(open.at(key({5,2,2})),lane)==4);
    auto packed=wilds::voxel_light::pack(8,8,8,9);
    assert(wilds::voxel_light::lane(packed,0)==8);
    assert(wilds::voxel_light::lane(packed,1)==8);
    assert(wilds::voxel_light::lane(packed,2)==8);
    assert(wilds::voxel_light::lane(packed,3)==9);
}
