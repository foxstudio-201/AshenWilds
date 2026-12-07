#include "render/TravelerAnimator.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <numeric>

static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char** argv)try{
    if(argc!=2)return 1;
    int count=0;auto clips=LoadModelAnimations(argv[1],&count);
    require(count>0,"missing model animations");
    Model skeleton{};skeleton.bones=clips[0].bones;skeleton.boneCount=clips[0].boneCount;
    std::vector<int> ids(count);std::iota(ids.begin(),ids.end(),0);
    TravelerAnimator actor,baseline;actor.Bind(skeleton,clips,ids);baseline.Bind(skeleton,clips,ids);
    auto joint=[&](std::string name){for(int i=0;i<skeleton.boneCount;++i)if(name==skeleton.bones[i].name)return i;throw std::runtime_error(name);};
    const int wrist=joint("hand.R"),elbow=joint("forearm.R"),ankle=joint("foot.L");
    const int feet[]={ankle,joint("foot.R")};
    auto clip=[&](std::string_view name)->const ModelAnimation&{
        for(int i=0;i<count;++i)if(name==clips[i].name)return clips[i];
        throw std::runtime_error(std::string(name));
    };
    const auto& run=clip("Run");
    require(run.frameCount>2,"run clip missing its stride");
    std::vector<Transform> pose,normal;
    const int hips=joint("hips_lower"),leftHand=joint("hand.L");
    for(auto gait:{"Walk","Run","CrouchWalk","RunJump1","RunJump2"}){
        for(auto overlay:{"SwordIdle","BlockCarry","SwordGuardRight","SwordGuardLeft","SwordGuardDual"}){
            clip(gait);clip(overlay);
            actor.Reset();baseline.Reset();
            float armTravel=0,footTravel=0;
            Vector3 lastFoot{};
            for(int frame=0;frame<75;++frame){
                auto gesture=frame==30&&std::string_view(overlay)=="SwordIdle"?BlockGesture::SlashRight:BlockGesture::None;
                actor.Update(gait,gesture,1.f/60,pose,true,false,0,overlay);
                baseline.Update(gait,BlockGesture::None,1.f/60,normal);
                for(int bone:{hips,feet[0],feet[1]}){
                    require(Vector3Distance(pose[bone].translation,normal[bone].translation)<.00001f,"upper pose displaced lower body");
                    require(std::abs(Vector4DotProduct(pose[bone].rotation,normal[bone].rotation))>.99999f,"upper pose rotated lower body");
                }
                if(frame>0)footTravel+=Vector3Distance(lastFoot,pose[ankle].translation);
                lastFoot=pose[ankle].translation;
                armTravel=std::max(armTravel,std::max(Vector3Distance(pose[wrist].translation,normal[wrist].translation),
                                                       Vector3Distance(pose[leftHand].translation,normal[leftHand].translation)));
                require(std::abs(Vector3Distance(pose[wrist].translation,pose[elbow].translation)-
                                 Vector3Distance(normal[wrist].translation,normal[elbow].translation))<.001f,"arm stretched");
            }
            require(footTravel>.05f&&armTravel>.05f,"missing stride or upper-body animation");
        }
    }
    UnloadModelAnimations(clips,count);
    std::puts("PASS: five movement clips retain both feet and hips under held-item, attack, block and guard poses.");
    return 0;
}catch(const std::exception& err){std::fprintf(stderr,"FAIL: %s\n",err.what());return 1;}
