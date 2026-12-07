#include "render/TravelerAnimator.h"
#include "raymath.h"
#include "world/VoxelWorld.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
constexpr float frameSeconds=.017f;  // raylib's glTF sampler
constexpr float fadeSeconds=.24f;
float smooth(float fraction){
    float u=std::clamp(fraction,0.f,1.f);
    return u*u*(3.f-2.f*u);
}
Transform blend(const Transform& a,const Transform& b,float t){
    return {Vector3Lerp(a.translation,b.translation,t),QuaternionSlerp(a.rotation,b.rotation,t),Vector3Lerp(a.scale,b.scale,t)};
}
Transform localToParent(const Transform& joint,const Transform& parent){
    Quaternion inverse=QuaternionInvert(parent.rotation);
    return {Vector3RotateByQuaternion(Vector3Subtract(joint.translation,parent.translation),inverse),
            QuaternionMultiply(inverse,joint.rotation),Vector3Divide(joint.scale,parent.scale)};
}
Transform inModel(const Transform& local,const Transform& parent){
    // Match raylib's BuildPoseFromParentJoints convention for joint translation.
    return {Vector3Add(parent.translation,Vector3RotateByQuaternion(local.translation,parent.rotation)),
            QuaternionMultiply(parent.rotation,local.rotation),Vector3Multiply(local.scale,parent.scale)};
}
bool groundGait(std::string_view name){return name.starts_with("Walk")||name.starts_with("Run")||name=="CrouchWalk";}
}

Transform TravelerAnimator::Clip::Sample(int joint,float frame,bool loop) const{
    int count=animation->frameCount;
    float f=loop?std::fmod(frame,float(count)):std::min(frame,float(count-1));
    int a=int(f),b=loop?(a+1)%count:std::min(a+1,count-1);
    int bones=animation->boneCount;
    return blend(local[a*bones+joint],local[b*bones+joint],f-a);
}

void TravelerAnimator::Bind(const Model& model,ModelAnimation* animations,const std::vector<int>& valid){
    Reset();
    clips_.clear();parents_.resize(model.boneCount);toolArm_.assign(model.boneCount,false);
    for(int i=0;i<model.boneCount;++i){
        int p=model.bones[i].parent;
        parents_[i]=p>=0&&p<i?p:-1;
        toolArm_[i]=std::string_view(model.bones[i].name)=="spine_01"||
                    std::string_view(model.bones[i].name)=="upperarm.R"||(parents_[i]>=0&&toolArm_[p]);
    }
    for(int index:valid){
        const auto& animation=animations[index];
        if(animation.boneCount!=model.boneCount||animation.frameCount<1)continue;
        auto& clip=clips_.emplace_back(Clip{&animation,{}});
        clip.local.reserve(size_t(animation.frameCount)*model.boneCount);
        for(int f=0;f<animation.frameCount;++f){
            auto* pose=animation.framePoses[f];
            for(int i=0;i<model.boneCount;++i)
                clip.local.push_back(parents_[i]<0?pose[i]:localToParent(pose[i],pose[parents_[i]]));
        }
    }
    base_.resize(model.boneCount);displayed_.resize(model.boneCount);
    gripPose_.resize(model.boneCount);
    gripSide_.assign(model.boneCount,-1);
    if(model.boneCount<=0)return;
    auto rest=model.bindPose;
    if(!rest&&!clips_.empty())rest=clips_.front().animation->framePoses[0];
    if(!rest)return;
    std::vector<Transform> raised(rest,rest+model.boneCount);
    // Frame 1 of Male1.blend: both arms bend about the model-space X axis.
    // Convert each rest-relative bend to the local axes of the current skin.
    constexpr Quaternion bends[]={{.103868723f,0,0,.994591117f},
                                  {-.289407969f,0,0,.957206011f},
                                  {-.108506024f,0,0,.994095862f}};
    constexpr std::string_view parts[]={"upperarm","forearm","hand"};
    for(int i=0;i<model.boneCount;++i){
        std::string_view name=model.bones[i].name;
        if(parents_[i]<0||!(name.ends_with(".R")||name.ends_with(".L")))continue;
        auto part=std::find(std::begin(parts),std::end(parts),name.substr(0,name.size()-2));
        if(part==std::end(parts))continue;
        const auto posed=QuaternionMultiply(bends[part-parts],rest[i].rotation);
        gripPose_[i]=QuaternionMultiply(QuaternionInvert(rest[parents_[i]].rotation),posed);
        gripSide_[i]=name.ends_with(".L")?1:0;
    }
    auto rotateChain=[&](int joint,Quaternion rotation){
        auto pivot=raised[joint].translation;
        for(int i=joint;i<int(raised.size());++i){
            int ancestor=i;
            while(ancestor>=0&&ancestor!=joint)ancestor=parents_[ancestor];
            if(ancestor<0)continue;
            raised[i].translation=Vector3Add(pivot,Vector3RotateByQuaternion(Vector3Subtract(raised[i].translation,pivot),rotation));
            raised[i].rotation=QuaternionMultiply(rotation,raised[i].rotation);
        }
    };
    ridingPose_.resize(model.boneCount);
    ridingLimb_.assign(model.boneCount,false);
    auto point=[&](std::string jointName,std::string endName,Vector3 direction){
        int joint=-1,end=-1;
        for(int i=0;i<model.boneCount;++i){
            if(jointName==model.bones[i].name)joint=i;
            if(endName==model.bones[i].name)end=i;
        }
        if(joint<0||end<0)return;
        auto axis=Vector3Normalize(Vector3Subtract(raised[end].translation,raised[joint].translation));
        rotateChain(joint,QuaternionFromVector3ToVector3(axis,Vector3Normalize(direction)));
        ridingLimb_[joint]=true;
    };
    for(std::string suffix:{".L",".R"}){
        float side=suffix==".L"?1.f:-1.f;
        for(int i=0;i<model.boneCount;++i)
            if("thigh"+suffix==model.bones[i].name)side=rest[i].translation.x>=0?1.f:-1.f;
        point("thigh"+suffix,"shin"+suffix,{side*.67f,-.36f,.78f});
        point("shin"+suffix,"foot"+suffix,{side*.10f,-.93f,-.27f});
        point("upperarm"+suffix,"forearm"+suffix,{side*.28f,-.70f,.61f});
        point("forearm"+suffix,"hand"+suffix,{-side*.24f,.12f,.96f});
        for(int i=0;i<model.boneCount;++i){
            if("foot"+suffix!=model.bones[i].name&&"hand"+suffix!=model.bones[i].name)continue;
            rotateChain(i,QuaternionMultiply(rest[i].rotation,QuaternionInvert(raised[i].rotation)));
            ridingLimb_[i]=true;
        }
    }
    for(int i=0;i<model.boneCount;++i)
        ridingPose_[i]=parents_[i]<0?raised[i]:localToParent(raised[i],raised[parents_[i]]);
}

void TravelerAnimator::Reset(){
    active_=outgoing_=action_=nullptr;
    clock_=oldClock_=transition_=actionTime_=0;
    gripWeight_={};ridingWeight_=0;
}
const TravelerAnimator::Clip* TravelerAnimator::Find(std::string_view name) const{
    auto found=std::find_if(clips_.begin(),clips_.end(),[&](const Clip& clip){return name==clip.animation->name;});
    return found==clips_.end()?nullptr:&*found;
}
void TravelerAnimator::Update(std::string_view motion,BlockGesture gesture,float dt,std::vector<Transform>& pose,bool rightHeld,bool leftHeld,float attackRate,const char* upperPose){
    if(clips_.empty())return;
    auto target=Find(motion);
    if(!target)target=Find("Idle");
    if(!target)target=&clips_.front();
    bool firstFrame=active_==nullptr;
    if(active_!=target){
        // During an interrupted fade start from the actual last mixed pose.
        outgoing_=transition_>=fadeSeconds&&active_&&std::string_view(active_->animation->name)!="Jump"?active_:nullptr;
        start_=base_;
        oldClock_=clock_;
        bool sync=active_&&groundGait(active_->animation->name)&&groundGait(target->animation->name);
        clock_=sync?std::fmod(clock_,float(active_->animation->frameCount))*target->animation->frameCount/active_->animation->frameCount:0.f;
        transition_=active_?0.f:fadeSeconds;
        active_=target;
    }
    if(gesture!=BlockGesture::None){
        const bool slash=gesture==BlockGesture::SlashLeft||gesture==BlockGesture::SlashRight;
        if(slash){
            action_=Find(gesture==BlockGesture::SlashRight?"SwordSlash1":"SwordSlash2");
            attackRate=wilds::ToolFor(wilds::IronShortSword)->attacksPerSecond;
        }else if(gesture==BlockGesture::Break){
            action_=Find(rightHeld?"Break2":(breakSide_?"Break2":"Break1"));
            breakSide_=!breakSide_;
        }else{
            action_=Find(placeSide_?"Place2":"Place1");
            placeSide_=!placeSide_;
        }
        actionRate_=attackRate>0&&action_?attackRate*(action_->animation->frameCount-1)*frameSeconds:1.f;
        actionTime_=0;gestureStart_=displayed_;
    }
    if(motion.starts_with("RunJump"))clock_=std::min(clock_+dt/frameSeconds,.667f/frameSeconds);
    else if(motion=="Jump")clock_=std::min(clock_+dt*2.5f/frameSeconds,.45f*(active_->animation->frameCount-1));
    else clock_=std::fmod(clock_+dt/frameSeconds,float(active_->animation->frameCount));
    if(outgoing_)oldClock_=std::fmod(oldClock_+dt/frameSeconds,float(outgoing_->animation->frameCount));
    transition_=std::min(transition_+dt,fadeSeconds);
    const float weight=smooth(transition_/fadeSeconds);
    if(action_)actionTime_+=dt*actionRate_;
    const float actionLength=action_?std::max(frameSeconds,(action_->animation->frameCount-1)*frameSeconds):frameSeconds;
    if(action_&&actionTime_>=actionLength)action_=nullptr;
    const float phase=actionTime_/actionLength;
    if(transition_==fadeSeconds)outgoing_=nullptr;
    pose.resize(base_.size());
    for(int side=0;side<2;++side){
        bool occupied=side==0?rightHeld:leftHeld;
        gripWeight_[side]=std::clamp(gripWeight_[side]+(occupied?dt:-dt)/.16f,0.f,1.f);
    }
    ridingWeight_=std::clamp(ridingWeight_+(motion=="Mounted"?1.f:-1.f)*dt/.18f,0.f,1.f);
    const auto* hold=Find(upperPose?upperPose:"SwordIdle");
    const bool carry=upperPose&&std::string_view(upperPose)=="BlockCarry";
    const bool guard=upperPose&&std::string_view(upperPose).find("Guard")!=std::string_view::npos;
    for(int i=0;i<int(pose.size());++i){
        float frame=clock_;
        auto local=active_->Sample(i,frame,motion!="Jump");
        if(motion=="Jump"&&parents_[i]<0)local.translation=active_->local[i].translation;
        if(weight<1.f){
            const auto& from=outgoing_?outgoing_->Sample(i,oldClock_,true):start_[i];
            local=blend(from,local,weight);
        }
        base_[i]=local;
        if(ridingWeight_>0&&i<int(ridingLimb_.size())&&ridingLimb_[i])local=blend(local,ridingPose_[i],smooth(ridingWeight_));
        int side=gripSide_[i];
        if(!hold&&side>=0&&gripWeight_[side]>0)
            local.rotation=QuaternionSlerp(local.rotation,gripPose_[i],smooth(gripWeight_[side]));
        if((guard||carry)&&hold&&toolArm_[i]){
            local=hold->Sample(i,0,false);
        }else if(side>=0&&hold&&gripWeight_[side]>0){
            local=blend(local,hold->Sample(i,clock_,true),smooth(gripWeight_[side]));
        }
        if(action_&&!guard&&toolArm_[i]){
            auto strike=action_->Sample(i,actionTime_/frameSeconds,false);
            // Layer the authored upper body on the current footwork.
            if(firstFrame)gestureStart_[i]=local;
            auto incoming=blend(gestureStart_[i],strike,smooth(phase/.09f));
            local=blend(incoming,local,smooth((phase-.90f)/.10f));
        }
        displayed_[i]=local;
        pose[i]=parents_[i]<0?local:inModel(local,pose[parents_[i]]);
    }
}
