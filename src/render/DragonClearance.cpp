#include "render/DragonClearance.h"
#include "world/VoxelWorld.h"
#include "raymath.h"
#include <array>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace wilds {
namespace {
struct Polygon {std::array<Vector3,10> vertices;int count=0;};
Polygon clip(const Polygon& polygon,bool xAxis,float edge,float sign){
    Polygon result;
    if(!polygon.count)return result;
    auto a=polygon.vertices[polygon.count-1];
    float da=((xAxis?a.x:a.z)-edge)*sign;
    for(int i=0;i<polygon.count;++i){
        auto b=polygon.vertices[i];
        float db=((xAxis?b.x:b.z)-edge)*sign;
        if((da<0)!=(db<0))result.vertices[result.count++]=Vector3Lerp(a,b,da/(da-db));
        if(db>=0)result.vertices[result.count++]=b;
        a=b;da=db;
    }
    return result;
}
}
DragonTerrainPatch::DragonTerrainPatch(const VoxelWorld& world,BoundingBox bounds){
    x0_=int(std::floor(bounds.min.x));z0_=int(std::floor(bounds.min.z));
    width_=int(std::floor(bounds.max.x))-x0_+1;
    depth_=int(std::floor(bounds.max.z))-z0_+1;
    if(width_<=0||depth_<=0||int64_t(width_)*depth_>16384)return;
    offsets_.reserve(size_t(width_)*depth_+1);
    const int low=std::max(world.FloorY(),int(std::floor(bounds.min.y)));
    std::vector<Block> column;
    for(int z=z0_;z<z0_+depth_;++z)for(int x=x0_;x<x0_+width_;++x){
        offsets_.push_back(solids_.size());
        int high=std::min(world.ColumnRoofBound(x,z),int(std::floor(bounds.max.y))+1);
        if(high<low)continue;
        column.clear();
        bool shaped=false,solid=false;
        for(int y=low;y<=high;++y){
            Block block=world.BodyMaterial(x,y,z);
            column.push_back(block);shaped|=IsStair(block)||VerticalSlab(block);solid|=IsSolid(block);
        }
        if(!solid)continue;
        const int divisions=shaped?2:1;
        float step=1.f/divisions;
        for(int iz=0;iz<divisions;++iz)for(int ix=0;ix<divisions;++ix){
            const float u=ix*step,v=iz*step;
            const auto first=solids_.size();
            for(int y=low;y<=high;++y){
                auto block=column[y-low];if(!IsSolid(block))continue;
                float bottom=y+BlockBottom(block,u+.5f*step,v+.5f*step);
                float top=y+BlockSurface(block,u+.5f*step,v+.5f*step);
                if(top<=bottom||top<=bounds.min.y+.0001f)continue;
                if(solids_.size()>first&&solids_.back().max.y==bottom)solids_.back().max.y=top;
                else solids_.push_back({{x+u,bottom,z+v},{x+u+step,top,z+v+step}});
                highest_=std::max(highest_,top);
            }
        }
    }
    offsets_.push_back(solids_.size());
}
DragonContact DragonTerrainPatch::Contact(Vector3 a,Vector3 b,Vector3 c,float floorLimit,const WingHinge* wing) const{
    DragonContact result;
    const auto low=Vector3Min(a,Vector3Min(b,c)),high=Vector3Max(a,Vector3Max(b,c));
    if(low.y>=highest_||Empty())return result;
    Polygon triangle;triangle.count=3;triangle.vertices[0]=a;triangle.vertices[1]=b;triangle.vertices[2]=c;
    constexpr float epsilon=.0001f;
    for(int z=std::max(z0_,int(std::floor(low.z)));z<=std::min(z0_+depth_-1,int(std::floor(high.z)));++z){
        for(int x=std::max(x0_,int(std::floor(low.x)));x<=std::min(x0_+width_-1,int(std::floor(high.x)));++x){
            int cell=(z-z0_)*width_+x-x0_;
            for(auto j=offsets_[cell];j<offsets_[cell+1];++j){
                const auto& box=solids_[j];
                if(low.y>=box.max.y||high.y<box.min.y||(!wing&&box.max.y>floorLimit))continue;
                auto poly=clip(clip(triangle,true,box.min.x+epsilon,1),true,box.max.x-epsilon,-1);
                poly=clip(clip(poly,false,box.min.z+epsilon,1),false,box.max.z-epsilon,-1);
                bool reachesBottom=false;
                for(int n=0;n<poly.count;++n)reachesBottom|=poly.vertices[n].y>=box.min.y;
                if(!reachesBottom)continue;
                for(int n=0;n<poly.count;++n){
                    Vector3 hit=poly.vertices[n];
                    float depth=box.max.y-hit.y;
                    if(depth<=epsilon)continue;
                    result.lift=std::max(result.lift,depth+.01f);
                    if(!wing)continue;
                    Vector3 arm=Vector3Subtract(hit,wing->origin);
                    float outward=Vector3DotProduct(arm,wing->outward);
                    if(outward<=.02f)continue;
                    float reach=std::hypot(outward,arm.y);
                    float above=box.max.y+.01f-wing->origin.y;
                    float angle=std::asin(std::clamp(above/reach,-1.f,1.f))-std::atan2(arm.y,outward);
                    result.angle=std::max(result.angle,angle);
                }
            }
        }
    }
    return result;
}
float DragonGroundClearance(const VoxelWorld& world,const Mesh& mesh,BoundingBox bounds,Matrix transform,std::span<const DragonSurfaceRange> surfaces){
    Vector3 lo{1e10f,1e10f,1e10f},hi{-1e10f,-1e10f,-1e10f};
    for(int i=0;i<8;++i){
        auto v=Vector3Transform({i&1?bounds.max.x:bounds.min.x,i&2?bounds.max.y:bounds.min.y,i&4?bounds.max.z:bounds.min.z},transform);
        lo=Vector3Min(lo,v);hi=Vector3Max(hi,v);
    }
    // Scan one block above the support limit to distinguish ledges from tall walls.
    DragonTerrainPatch terrain(world,{lo,{hi.x,std::max(hi.y,transform.m13+1.f),hi.z}});
    if(terrain.Empty())return 0;
    float lift=0;
    const DragonSurfaceRange whole{0,mesh.vertexCount};
    if(surfaces.empty())surfaces={&whole,1};
    for(auto range:surfaces)for(int i=range.first;i+2<range.first+range.count;i+=3){
        Vector3 tri[3];std::memcpy(tri,mesh.vertices+3*i,sizeof(tri));
        for(auto& v:tri)v=Vector3Transform(v,transform);
        lift=std::max(lift,terrain.Contact(tri[0],tri[1],tri[2],transform.m13+1.001f).lift);
    }
    return lift;
}
}
