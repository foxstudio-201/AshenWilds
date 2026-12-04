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
    const auto run=std::find_if(clips,clips+count,[](const ModelAnimation& clip){
        return std::string_view(clip.name)=="RunForward";
    });
    require(run!=clips+count,"missing forward sprint");
    for(int side=0;side<2;++side){
        float supportTravel=0;
        for(int frame=1;frame<run->frameCount;++frame){
            const auto* before=run->framePoses[frame-1];
            const auto* after=run->framePoses[frame];
            const auto foot=feet[side],other=feet[1-side];
            if(before[foot].translation.y+.02f<before[other].translation.y &&
               after[foot].translation.y+.02f<after[other].translation.y)
                supportTravel+=after[foot].translation.z-before[foot].translation.z;
        }
        std::printf("RunForward support travel %s: %.3f m\n",skeleton.bones[feet[side]].name,supportTravel);
        require(supportTravel<-.15f,"sprint stance foot must travel backwards relative to the body");
    }
    std::vector<Transform> pose,normal,prior;
    auto step=[&](const char* gait,BlockGesture event,float dt){
        actor.Update(gait,event,dt,pose);baseline.Update(gait,BlockGesture::None,dt,normal);
    };
    if(std::filesystem::path(argv[1]).filename()=="player.glb"){
        const int pelvis=joint("pelvis"),neck=joint("neck");
        float minLean=90.f,maxLean=-90.f;
        step("Idle",BlockGesture::None,0);
        for(int i=0;i<120;++i){
            step("RunForward",BlockGesture::None,1.f/60);
            if(i<20)continue; // Let the walk-to-sprint crossfade finish.
            const auto torso=Vector3Subtract(pose[neck].translation,pose[pelvis].translation);
            const float lean=std::atan2(torso.z,torso.y)*RAD2DEG;
            minLean=std::min(minLean,lean);maxLean=std::max(maxLean,lean);
        }
        std::printf("RunForward pelvis-to-neck forward lean: %.3f to %.3f degrees\n",minLean,maxLean);
        // The authored Male1 sprint ranges from 21.135 to 21.178 degrees.
        require(minLean>21.0f&&maxLean<21.3f,"male sprint lost the authored root and spine lean");
        actor.Reset();baseline.Reset();
    }
    step("Idle",BlockGesture::None,0);
    float lowerArm=Vector3Distance(pose[wrist].translation,pose[elbow].translation);
    for(auto gait:{"WalkForward","RunForward","SwimSlow","SwimFast","DiveDown","TreadWater","Idle"}){
        prior=pose;step(gait,BlockGesture::None,0);
        for(int i=0;i<skeleton.boneCount;++i)
            require(Vector3Distance(prior[i].translation,pose[i].translation)<.00002f,"pop on interrupted transition");
        for(int f=0;f<8;++f){
            step(gait,BlockGesture::None,1.f/60);
            require(std::abs(Vector3Distance(pose[wrist].translation,pose[elbow].translation)-lowerArm)<.0002f,"stretch during fade");
        }
    }
    Vector3 hit[2]{};int test=0;
    for(auto event:{BlockGesture::Break,BlockGesture::Place}){
        float travel=0;
        for(int f=0;f<50;++f){
            step("WalkForward",f==0?event:BlockGesture::None,1.f/60);
            require(Vector3Distance(pose[ankle].translation,normal[ankle].translation)<1.e-6f,"gesture interrupted the legs");
            travel=std::max(travel,Vector3Distance(pose[wrist].translation,normal[wrist].translation));
            if(f==9)hit[test]=pose[wrist].translation;
        }
        require(travel>.22f,"right hand did not act");
        require(Vector3Distance(pose[wrist].translation,normal[wrist].translation)<.001f,"gesture did not release");
        ++test;
    }
    require(Vector3Distance(hit[0],hit[1])>.13f,"gestures too similar");
    for(int i=0;i<10;++i)step("SwimSlow",i==0?BlockGesture::Break:BlockGesture::None,1.f/60);
    prior=pose;step("DiveDown",BlockGesture::Place,0);
    require(Vector3Distance(prior[wrist].translation,pose[wrist].translation)<.0001f,"hand jumped on a repeated click");
    actor.Reset();baseline.Reset();step("WalkForward",BlockGesture::None,.25f);
    step("Jump",BlockGesture::None,.25f);prior=pose;
    for(int f=0;f<65;++f){step("Jump",BlockGesture::None,1.f/60);
        for(int i=0;i<skeleton.boneCount;++i)require(Vector3Distance(prior[i].translation,pose[i].translation)<.00002f,"airborne pose drift");}
    step("Idle",BlockGesture::None,0);
    for(int i=0;i<skeleton.boneCount;++i)require(Vector3Distance(prior[i].translation,pose[i].translation)<.00002f,"landing restarted jump clip");
    const auto* rest=clips[ids.front()].framePoses[0]; // Bind fallback used by this headless fixture.
    const char* segments[]={"upperarm","forearm","hand"};
    const float bends[]={2.f*std::asin(.103868723f),2.f*std::asin(-.289407969f),2.f*std::asin(-.108506024f)};
    for(int mask:{1,2,3,0}){
        for(auto gait:{"Idle","WalkForward","RunForward","Mounted"}){
            for(int f=0;f<30;++f){
                actor.Update(gait,BlockGesture::None,1.f/60,pose,mask&1,mask&2);
                baseline.Update(gait,BlockGesture::None,1.f/60,normal);
            }
            for(int side=0;side<2;++side)for(int k=0;k<3;++k){
                int bone=joint(std::string(segments[k])+(side?".L":".R"));
                int parent=skeleton.bones[bone].parent;
                auto local=QuaternionMultiply(QuaternionInvert(pose[parent].rotation),pose[bone].rotation);
                auto expected=(mask&(1<<side))?QuaternionMultiply(QuaternionInvert(rest[parent].rotation),
                    QuaternionMultiply(QuaternionFromAxisAngle({1,0,0},bends[k]),rest[bone].rotation)):
                    QuaternionMultiply(QuaternionInvert(normal[parent].rotation),normal[bone].rotation);
                require(std::abs(Vector4DotProduct(local,expected))>.99999f,"independent left/right authored grip");
            }
            require(Vector3Distance(pose[ankle].translation,normal[ankle].translation)<.0001f,"hand pose changed legs");
        }
    }
    UnloadModelAnimations(clips,count);
    std::puts("PASS: local-space crossfades, interrupted transitions, constant arm length, separate strikes and placement, moving legs and wrist continuity.");
    return 0;
}catch(const std::exception& err){std::fprintf(stderr,"FAIL: %s\n",err.what());return 1;}
