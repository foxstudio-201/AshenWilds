#pragma once
#include "raylib.h"
#include <vector>
#include <span>
namespace wilds {
class VoxelWorld;
struct WingHinge { Vector3 origin,outward; };
struct DragonContact {float lift=0, angle=0;};
class DragonTerrainPatch {
public:
    DragonTerrainPatch(const VoxelWorld& world,BoundingBox bounds);
    bool Empty() const{return solids_.empty();}
    DragonContact Contact(Vector3 a,Vector3 b,Vector3 c,float floorLimit,const WingHinge* wing=nullptr) const;
private:
    int x0_=0,z0_=0,width_=0,depth_=0;
    float highest_=-1.e10f;
    std::vector<size_t> offsets_;
    std::vector<BoundingBox> solids_;
};
struct DragonSurfaceRange {int first,count;};
float DragonGroundClearance(const VoxelWorld& world,const Mesh& mesh,BoundingBox bounds,Matrix transform,std::span<const DragonSurfaceRange> surfaces={});
}

