#pragma once
#include "raylib.h"
#include <deque>
#include <vector>

namespace wilds {
class VoxelWorld;
struct TailSocket {int parent;Vector3 tip{};float clearance=.035f;};
class DragonTail {
public:
    void Step(std::vector<Matrix>& skeleton,const std::vector<TailSocket>& sockets,Matrix body,Vector3 origin,
              Vector3 wind,double age,float size,const VoxelWorld& world,bool cruising=false,float flare=0.f);
private:
    struct Frame {
        Vector3 pivot{};
        Quaternion rotation{};
        float length=0;
    };
    struct Link {
        int bone,parent,depth;
        Frame from{},to{};
        Vector3 pivot{},tip{},velocity{},axis{},up{};
        Vector3 courseAxis{};
        float distanceBack=0;
        Matrix correction{};
    };
    std::vector<Link> links_;
    std::vector<int> driver_;
    std::deque<Vector3> flightPath_;
    Vector3 origin_{};
    double age_=-1;
};
}
