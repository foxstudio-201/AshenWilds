#include "world/VoxelWorld.h"
#include "world/Overworld263.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
struct Point { double x,y,z; };
int cell(int p,int width){return int(std::floor(double(p)/width));}
constexpr int spacing=80;
}
VoxelWorld::CaveChunk VoxelWorld::BuildCaves(int ox,int oz)const{
    CaveChunk chunk;
    // Each network owns its links to the east and south. Nearby chunks evaluate
    // those same world-space paths, including paths which start over the border.
    auto chamber=[&](Point p,double rx,double ry,double rz){
        if(p.x+rx<ox||p.z+rz<oz||p.x-rx>=ox+Chunk||p.z-rz>=oz+Chunk)return;
        for(int z=std::max(oz,int(std::floor(p.z-rz)));z<std::min(oz+Chunk,int(std::ceil(p.z+rz)));++z){
            for(int x=std::max(ox,int(std::floor(p.x-rx)));x<std::min(ox+Chunk,int(std::ceil(p.x+rx)));++x){
                const double u=(x+.5-p.x)/rx,v=(z+.5-p.z)/rz,inside=1-u*u-v*v;
                if(inside<=0)continue;
                double vertical=ry*std::sqrt(inside);
                int lo=std::max(Bottom+3,int(std::ceil(p.y-vertical-.5))),hi=int(std::floor(p.y+vertical-.5));
                if(lo<=hi)chunk[(z-oz)*Chunk+x-ox].push_back({short(lo),short(hi)});
            }
        }
    };
    auto tunnel=[&](Point a,Point b,double bend,double radius){
        if(std::max(a.x,b.x)+std::abs(bend)+radius+2<ox||std::min(a.x,b.x)-std::abs(bend)-radius-2>=ox+Chunk||
           std::max(a.z,b.z)+std::abs(bend)+radius+2<oz||std::min(a.z,b.z)-std::abs(bend)-radius-2>=oz+Chunk)return;
        double dx=b.x-a.x,dz=b.z-a.z,len=std::max(1.,std::hypot(dx,dz));
        int steps=int(std::ceil(std::hypot(len,b.y-a.y)/1.6));
        for(int i=0;i<=steps;++i){double t=double(i)/steps,s=std::sin(t*3.141592654),offset=bend*s;
            double r=radius*(1+.18*std::sin(6.2831853*t));
            chamber({a.x+t*dx-offset*dz/len,std::lerp(a.y,b.y,t)+s*1.4,a.z+t*dz+offset*dx/len},r,r*.82,r);
        }
    };
    auto node=[&](int gx,int gz,int tier){
        uint32_t n=Hash(gx,gz,uint32_t(recipe.seed)+3491+tier*73);
        int x=gx*spacing+24+int(n%32),z=gz*spacing+24+int((n>>8)%32);
        return Point{double(x),tier?-74.-int((n>>17)%32):double(SampleColumn(x,z).height)-17.-int((n>>17)%12),double(z)};
    };
    for(int gz=cell(oz-105,spacing);gz<=cell(oz+Chunk+16,spacing);++gz)
        for(int gx=cell(ox-105,spacing);gx<=cell(ox+Chunk+16,spacing);++gx){
            uint32_t h=Hash(gx,gz,uint32_t(recipe.seed)+971);
            for(int tier=0;tier<2;++tier){
                auto a=node(gx,gz,tier);double r=5+(h>>(tier*9))%8+tier*2;
                chamber(a,r,3+r*.43,r*(.76+(h%5)*.09));
                tunnel(a,node(gx+1,gz,tier),int(h%19)-9,2.7+(h>>11)%3);
                if(tier||h%4)tunnel(a,node(gx,gz+1,tier),int((h>>8)%19)-9,2.5+(h>>19)%3);
            }
            auto a=node(gx,gz,0);
            if(h%3==0)tunnel(a,node(gx,gz,1),9.,3.1);
            int px=int(a.x)+(h&1?29:-29),pz=int(a.z)+int((h>>8)%25)-12;
            int surface=SampleColumn(px,pz).height;
            if(surface>RiverCellY+2&&std::hypot(px-80.,pz-104.)>18&&std::hypot(px-72.,pz-72.)>13)
                tunnel(a,{double(px),double(surface+3),double(pz)},3.,4.0+(h%3)*.5);
        }
    for(auto& spans:chunk){
        std::sort(spans.begin(),spans.end(),[](auto a,auto b){return a.bottom<b.bottom;});size_t count=0;
        for(auto span:spans){
            if(count&&spans[count-1].top+1>=span.bottom)spans[count-1].top=std::max(spans[count-1].top,span.top);
            else spans[count++]=span;
        }
        spans.resize(count);
    }
    return chunk;
}
const VoxelWorld::CaveColumn& VoxelWorld::CavesAt(int x,int z)const{
    if(Modern())return NativeChunk(x,z).cavities[(z&15)*16+(x&15)];
    ChunkPos q{cell(x,Chunk),cell(z,Chunk)};auto it=caves_.find(q);
    if(it==caves_.end())it=caves_.emplace(q,BuildCaves(q.first*Chunk,q.second*Chunk)).first;
    return it->second[(z-q.second*Chunk)*Chunk+x-q.first*Chunk];
}
bool VoxelWorld::CaveAir(int x,int y,int z)const{
    for(auto span:CavesAt(x,z)){if(y<span.bottom)return false;if(y<=span.top)return true;}
    return false;
}
}
