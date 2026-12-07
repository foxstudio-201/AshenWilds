#pragma once
#include "raylib.h"
#include <array>
#include <string_view>
#include <vector>

enum class BlockGesture { None, Break, Place, SlashRight, SlashLeft };

// raylib exposes global joint transforms. Blend the corresponding local rotations
// before rebuilding the hierarchy, so wrists and held items stay on their arms.
class TravelerAnimator {
public:
    void Bind(const Model& model, ModelAnimation* animations, const std::vector<int>& valid);
    void Reset();

    void Update(std::string_view motion, BlockGesture gesture, float dt, std::vector<Transform>& pose,bool rightHeld=false,bool leftHeld=false,float attackRate=0,const char* upperPose=nullptr);
private:
    struct Clip {
        const ModelAnimation* animation;
        std::vector<Transform> local;
        Transform Sample(int joint, float frame, bool loop) const;
    };
    const Clip* Find(std::string_view name) const;
    std::vector<Clip> clips_;
    std::vector<int> parents_;
    std::vector<bool> toolArm_;
    std::vector<Quaternion> gripPose_;
    std::vector<int> gripSide_;
    std::vector<Transform> ridingPose_;
    std::vector<bool> ridingLimb_;
    float actionRate_=1.f;
    bool breakSide_=false,placeSide_=false;
    float ridingWeight_=0;
    std::array<float,2> gripWeight_{};
    std::vector<Transform> base_, start_, displayed_, gestureStart_;
    const Clip *active_=nullptr, *outgoing_=nullptr, *action_=nullptr;
    float clock_=0, oldClock_=0, transition_=0, actionTime_=0;
};
