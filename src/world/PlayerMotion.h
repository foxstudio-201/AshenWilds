#pragma once
#include "world/VoxelWorld.h"

namespace wilds {
enum class WaterMotion { Dry, Tread, Slow, Fast, Dive };
struct MoveInput {
    float forward=0,side=0;
    bool jump=false,sneak=false,sprint=false,jumpPressed=false,forwardPressed=false;
};
class PlayerMotion {
public:
    void Update(VoxelWorld& world,const MoveInput& input,float seconds);
    void Respawn(VoxelWorld& world);
    static bool Underwater(const VoxelWorld& world,float x,float y,float z);
    static bool InLava(const VoxelWorld& world,float x,float y,float z);
    static bool Overlaps(const Traveler& p,Cell b,Block type=Block::Stone,int64_t seed=0);
    static bool ClearBody(const VoxelWorld& world,float x,float y,float z,float radius,float height);
    static constexpr float BodyRadius=.30f;
    std::array<float,2> HorizontalVelocity() const{return {vx_,vz_};}
    float VerticalSpeed() const{return vy_;}
    bool Grounded() const {return grounded_;}
    bool Sprinting() const {return sprintLatch_;}
    WaterMotion Swimming() const {return waterMotion_;}
    float stride=0, speed=0;
private:
    WaterMotion waterMotion_=WaterMotion::Dry;
    void Step(VoxelWorld& world,const MoveInput& input,float dt);
    float vx_=0,vy_=0,vz_=0,accumulator_=0,jumpTimer_=0,forwardTimer_=0,fallPeak_=-500,drownClock_=0;
    float vortexTime_=0,vortexCooldown_=0;
    bool grounded_=false,sprintLatch_=false,pendingJump_=false;
};
}
