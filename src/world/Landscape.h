#pragma once
#include "world/Overworld263.h"
#include <functional>

namespace wilds {
int LandscapeLift(int x,int z,int ground,int64_t seed);

// Immutable catchment. Every parent leads to an ocean outlet and never rises.
class RiverBasin {
public:
    static constexpr int Span=2048,Step=32,Width=Span/Step+1;
    struct Node {
        int x,z,ground,water,parent=-1,catchment=1;
    };
    RiverBasin(int x,int z,int64_t seed,const std::function<int(int,int)>& height,
               const std::function<bool(int,int,int)>& outlet={});
    struct Surface {int ground,water;std::array<float,3> velocity;bool spring;};
    std::optional<Surface> Sample(int x,int z,int ground) const;
    void Raster(TerrainChunk263& chunk) const;
    const std::vector<Node>& Nodes() const{return nodes_;}
    size_t RiverCount()const{return segments_.size();}
private:
    struct Segment {int from,to;float width;bool source;};
    std::vector<Node> nodes_;
    std::vector<Segment> segments_;
    std::map<std::pair<int,int>,std::vector<int>> buckets_;
};
class StreamPlanner;
void FitStreamToSurface(int* plan,int ground,int surface,int landscape);
void RasterStreams(TerrainChunk263& chunk,const StreamPlanner& planner,int landscape);

class StreamPlate {
public:
    static constexpr int Span=1024;
    StreamPlate(int tileX,int tileZ,int64_t seed,const std::function<int(int,int)>& height);
    std::optional<RiverBasin::Surface> Sample(int x,int z,int ground) const;
    void Raster(TerrainChunk263& chunk) const;
private:
    struct Reach {float x,z,ex,ez,start,end,width,depth;bool source;};
    struct Pool {float x,z,radius;int level;};
    std::vector<Reach> reaches_;
    std::vector<Pool> pools_;
    std::map<std::pair<int,int>,std::vector<int>> buckets_;
};
}
