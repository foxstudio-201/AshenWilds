#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <unordered_map>

namespace wilds::voxel_light {
using Packed = uint32_t;
constexpr Packed LaneMask=0x0f0f0f0f;
constexpr Packed BorrowGuard=0x20202020;
constexpr Packed CarryMask=0x10101010;

constexpr Packed halfLess(Packed a,Packed b){
    Packed d=(((a&LaneMask)|BorrowGuard)-(b&LaneMask))&CarryMask;
    return (d>>1)|(d>>2)|(d>>3)|(d>>4);
}
constexpr Packed less(Packed a,Packed b){return halfLess(a,b)|(halfLess(a>>4,b>>4)<<4);}
constexpr Packed maximum(Packed a,Packed b){return a^((a^b)&less(a,b));}
constexpr Packed halfDecrement(Packed value){
    Packed d=((value&LaneMask)|BorrowGuard)-0x01010101;
    Packed underflow=d&CarryMask;
    return (d+(underflow>>4))&LaneMask;
}
constexpr Packed decrement(Packed value){return halfDecrement(value)|(halfDecrement(value>>4)<<4);}
constexpr Packed pack(int r,int g,int b,int sky){
    return Packed(r&15)|(Packed(g&15)<<4)|(Packed(b&15)<<8)|(Packed(sky&15)<<12);
}
constexpr int lane(Packed value,int index){return int((value>>(index*4))&15);}
constexpr float normalized(Packed value,int index){return float(lane(value,index))/15.f;}

template<class Node,class KeyFn,class PassableFn,class NeighborFn>
void propagate(std::unordered_map<int64_t,Packed>& field,std::deque<Node>& wave,
               KeyFn keyOf,PassableFn passable,NeighborFn neighbor){
    while(!wave.empty()){
        Node p=wave.front();wave.pop_front();const auto key=keyOf(p);
        auto found=field.find(key);if(found==field.end())continue;
        const Packed next=decrement(found->second);if(next==0)continue;
        for(int i=0;i<6;++i){
            Node q=neighbor(p,i);if(!passable(q))continue;
            const auto qKey=keyOf(q);auto it=field.find(qKey);
            if(it==field.end()){field.emplace(qKey,next);wave.push_back(q);continue;}
            const Packed merged=maximum(it->second,next);
            if(merged!=it->second){it->second=merged;wave.push_back(q);}
        }
    }
}
}
