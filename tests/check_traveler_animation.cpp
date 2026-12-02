#include "render/TravelerAnimator.h"
#include "raymath.h"
#include <cmath>
#include <cstdio>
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
    std::vector<Transform> pose,normal,prior;
    auto step=[&](const char* gait,BlockGesture event,float dt){
        actor.Update(gait,event,dt,pose);baseline.Update(gait,BlockGesture::None,dt,normal);
    };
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
    auto shoulder=joint("upperarm.R");
    auto parent=skeleton.bones[shoulder].parent;
    actor.Reset();baseline.Reset();
    Vector3 anchor{};
    for(auto gait:{"Idle","WalkForward","RunForward","Jump","SwimFast","DiveDown"}){
        for(int f=0;f<55;++f){
            actor.Update(gait,f==24?BlockGesture::Break:BlockGesture::None,1.f/60,pose,true);
            baseline.Update(gait,BlockGesture::None,1.f/60,normal);
            if(f<16)continue;
            Vector3 hand=Vector3RotateByQuaternion(Vector3Subtract(pose[wrist].translation,pose[shoulder].translation),QuaternionInvert(pose[parent].rotation));
            if(std::string_view(gait)=="Idle"&&f==16)anchor=hand;
            require(Vector3Distance(anchor,hand)<.0002f,"emissive grip changed with gait or swing");
            require(Vector3Distance(pose[ankle].translation,normal[ankle].translation)<.0001f,"raised arm changed locomotion");
            if(std::string_view(gait)=="Idle")require(pose[wrist].translation.y>normal[wrist].translation.y+.25f,"torch hand did not rise");
        }
    }
    for(int f=0;f<20;++f)step("WalkForward",BlockGesture::None,1.f/60);
    require(Vector3Distance(pose[wrist].translation,normal[wrist].translation)<.0002f,"torch grip did not release");
    UnloadModelAnimations(clips,count);
    std::puts("PASS: local-space crossfades, interrupted transitions, constant arm length, separate strikes and placement, moving legs and wrist continuity.");
    return 0;
}catch(const std::exception& err){std::fprintf(stderr,"FAIL: %s\n",err.what());return 1;}
