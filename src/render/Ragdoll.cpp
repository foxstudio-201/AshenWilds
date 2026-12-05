#include "render/TitleScene.h"
#include "world/VoxelWorld.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <string_view>

void TitleScene::BeginRagdoll(Vector3 feet,float yaw){
    joints_.clear();links_.clear();collapsePose_=pose_;ragYaw_=yaw;ragAccumulator_=0;
    if(pose_.empty())return;
    feet.y+=footOffset_;
    bodyWorld_=MatrixMultiply(MatrixMultiply(MatrixScale(playerScale_,playerScale_,playerScale_),MatrixRotateY(PI-yaw)),MatrixTranslate(feet.x,feet.y,feet.z));
    worldBody_=MatrixInvert(bodyWorld_);
    std::vector<int> byBone(pose_.size(),-1);
    auto add=[&](int bone,Vector3 p,float r){
        auto kick=Vector3RotateByAxisAngle({.32f,0,(p.y-feet.y)*1.77f-.35f},{0,1,0},PI-yaw);
        joints_.push_back({bone,p,p,Vector3Subtract(p,Vector3Scale(kick,1.f/120)),r});
        return int(joints_.size())-1;
    };
    for(int i=0;i<int(pose_.size());++i){
        std::string_view n(importedPlayer_.bones[i].name);
        auto base=n.substr(0,n.find('.'));
        if(base=="pelvis"||base=="spine_01"||base=="spine_02"||base=="neck"||base=="head"||base=="upperarm"||base=="forearm"||base=="hand"||base=="thigh"||base=="shin"||base=="foot"||base=="ball")
            byBone[i]=add(i,Vector3Transform(pose_[i].translation,bodyWorld_),base=="pelvis"||base=="spine_02"?.135f:.075f);
    }
    owners_.assign(pose_.size(),-1);
    for(int i=0;i<int(pose_.size());++i)
        for(int b=i;b>=0;b=importedPlayer_.bones[b].parent)if(byBone[b]>=0){owners_[i]=byBone[b];break;}
    aims_.assign(joints_.size(),-1);
    auto link=[&](int a,int b){links_.push_back({a,b,Vector3Distance(joints_[a].pos,joints_[b].pos)});};
    for(int j=0;j<int(aims_.size());++j){
        int bone=joints_[j].bone,par=importedPlayer_.bones[bone].parent;
        if(par>=0 && owners_[par]>=0){int k=owners_[par];link(k,j);if(aims_[k]<0)aims_[k]=j;}
        if(bone==headBone_){auto p=Vector3Transform(rig_.HeadTop(pose_),bodyWorld_);
            p=Vector3Lerp(joints_[j].pos,p,.65f);int top=add(-1,p,.17f);link(j,top);aims_[j]=top;}
    }
    // Brace the rib cage and pelvis across both shoulders and hips.
    auto torso=[&](int j){std::string_view n(importedPlayer_.bones[joints_[j].bone].name);
        return n=="pelvis"||n=="spine_02"||n.starts_with("upperarm")||n.starts_with("thigh");};
    for(int i=0;i<int(aims_.size());++i)if(torso(i))for(int j=0;j<i;++j)if(torso(j))link(i,j);
}
void TitleScene::StepRagdoll(const wilds::VoxelWorld& world,float dt,float time){
    if(joints_.empty())return;
    constexpr float step=1.f/120;ragAccumulator_+=std::min(dt,.12f);
    auto collide=[&](Node& n){
        auto &p=n.pos;float r=n.radius;
        for(int y=int(std::floor(p.y-r));y<=int(std::floor(p.y+r));++y)
        for(int x=int(std::floor(p.x-r));x<=int(std::floor(p.x+r));++x)
        for(int z=int(std::floor(p.z-r));z<=int(std::floor(p.z+r));++z){
            if(!wilds::IsSolid(world.BodyMaterial(x,y,z)))continue;
            Vector3 closest{std::clamp(p.x,float(x),x+1.f),std::clamp(p.y,float(y),y+1.f),std::clamp(p.z,float(z),z+1.f)};
            auto d=Vector3Subtract(p,closest);float l=Vector3Length(d);
            if(l>1e-5f&&l<r){p=Vector3Add(closest,Vector3Scale(d,r/l));
                if(d.y>0){n.prev.x=std::lerp(n.prev.x,p.x,.21f);n.prev.z=std::lerp(n.prev.z,p.z,.21f);}}
            else if(l<=1e-5f)p.y=y+1.f+r;
        }
    };
    while(ragAccumulator_>=step){
        ragAccumulator_-=step;
        for(auto& n:joints_){auto p=n.pos;n.pos=Vector3Add(p,Vector3Scale(Vector3Subtract(p,n.prev),.995f));n.pos.y-=15.f*step*step;n.prev=p;}
        for(int k=0;k<6;++k){
            for(auto [a,b,length]:links_){auto d=Vector3Subtract(joints_[b].pos,joints_[a].pos);float l=Vector3Length(d);
                if(l<1e-6f)continue;auto adjust=Vector3Scale(d,.5f*(l-length)/l);joints_[a].pos=Vector3Add(joints_[a].pos,adjust);joints_[b].pos=Vector3Subtract(joints_[b].pos,adjust);}
            for(auto& n:joints_)collide(n);
        }
    }
    for(int i=0;i<int(pose_.size());++i){
        int k=owners_[i];if(k<0)continue;const auto& n=joints_[k];int a=aims_[k];
        auto point=[&](Vector3 p){return Vector3Transform(p,worldBody_);};
        Quaternion q=QuaternionIdentity();
        if(a<0){int parent=importedPlayer_.bones[n.bone].parent;if(parent>=0)a=owners_[parent];}
        if(a>=0){
            auto from=Vector3Normalize(Vector3Subtract(point(joints_[a].start),point(n.start)));
            auto to=Vector3Normalize(Vector3Subtract(point(joints_[a].pos),point(n.pos)));
            q=QuaternionFromVector3ToVector3(from,to);
        }
        pose_[i].translation=Vector3Add(point(n.pos),Vector3RotateByQuaternion(Vector3Subtract(collapsePose_[i].translation,point(n.start)),q));
        pose_[i].rotation=QuaternionMultiply(q,collapsePose_[i].rotation);
    }
    rig_.Skin(importedPlayer_,pose_);
    if(canDress_)wardrobe_.Update(rig_.SkinMatrices(),dt,time,"Idle",-footOffset_/playerScale_,180-ragYaw_*RAD2DEG);
}
