#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include <string>
#include <map>

namespace wilds {
struct GoblinBone {std::string name;float length;};
using GoblinPose=std::vector<Matrix>;

class GoblinRagdoll {
public:
    void Begin(const GoblinCorpse& corpse,const std::vector<GoblinBone>& bones,const GoblinPose& pose);
    struct RigJoint {int parent;Vector3 center;float radius;};
    void BeginRig(Vector3 origin,Vector3 velocity,const std::vector<RigJoint>& joints,const std::vector<Matrix>& worldPose,float scale);
    struct ContactSphere {Vector3 position;float radius;const GoblinRagdoll* owner;};
    struct Contacts {
        std::map<std::array<int,3>,std::vector<ContactSphere>> cells;
        std::vector<ContactSphere> cores;
    };
    void AddContacts(Contacts& contacts) const;
    void Update(const VoxelWorld& world,float age,float restTime=GoblinCorpse::RestTime,float sinkDepth=1.8f,const Contacts* others=nullptr);
    GoblinPose pose;
private:
    struct Particle {Vector3 position,previous;float radius;};
    struct Link {int a,b;float low,high;};
    struct Frame {int root,tip,side,parent;Vector3 socket;};
    Vector3 origin_{};
    float simulated_=0;
    bool sinking_=false;
    std::vector<Particle> particles_;
    std::vector<Link> links_,separation_;
    std::vector<Frame> frames_;
    std::vector<int> owner_;
    GoblinPose bindings_;
    ContactSphere Core() const;
    Matrix FrameMatrix(Frame frame) const;
};
}
