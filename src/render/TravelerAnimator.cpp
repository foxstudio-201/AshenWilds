#include "render/TravelerAnimator.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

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
        toolArm_[i]=std::string_view(model.bones[i].name)=="clavicle.R"||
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
    lightPose_.resize(model.boneCount);
    if(model.boneCount<=0)return;
    auto rest=model.bindPose;
    if(!rest&&!clips_.empty())rest=clips_.front().animation->framePoses[0];
    if(!rest)return;
    std::vector<Transform> raised(rest,rest+model.boneCount);
    int upper=-1,elbow=-1,wrist=-1;
    for(int i=0;i<model.boneCount;++i){
        std::string_view name=model.bones[i].name;
        if(name=="upperarm.R")upper=i;
        if(name=="forearm.R")elbow=i;
        if(name=="hand.R")wrist=i;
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
    if(upper>=0&&elbow>=0&&wrist>=0){
        const float side=raised[upper].translation.x>=0?1.f:-1.f;
        auto pointLimb=[&](int joint,int child,Vector3 direction){
            auto from=Vector3Normalize(Vector3Subtract(raised[child].translation,raised[joint].translation));
            rotateChain(joint,QuaternionFromVector3ToVector3(from,Vector3Normalize(direction)));
        };
        pointLimb(upper,elbow,{side*.45f,-.40f,.80f});
        pointLimb(elbow,wrist,{side*.12f,.82f,.48f});
        rotateChain(wrist,QuaternionMultiply(rest[wrist].rotation,QuaternionInvert(raised[wrist].rotation)));
    }
    for(int i=0;i<model.boneCount;++i)
        lightPose_[i]=parents_[i]<0?raised[i]:localToParent(raised[i],raised[parents_[i]]);
}

void TravelerAnimator::Reset(){
    active_=outgoing_=action_=nullptr;
    clock_=oldClock_=transition_=actionTime_=0;
    lightWeight_=0;
}
const TravelerAnimator::Clip* TravelerAnimator::Find(std::string_view name) const{
    auto found=std::find_if(clips_.begin(),clips_.end(),[&](const Clip& clip){return name==clip.animation->name;});
    return found==clips_.end()?nullptr:&*found;
}
void TravelerAnimator::Update(std::string_view motion,BlockGesture gesture,float dt,std::vector<Transform>& pose,bool carryLight){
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
        action_=Find(gesture==BlockGesture::Break?"BreakBlock":"PlaceBlock");
        actionTime_=0;gestureStart_=displayed_;
    }
    clock_=std::fmod(clock_+dt/frameSeconds,float(active_->animation->frameCount));
    if(outgoing_)oldClock_=std::fmod(oldClock_+dt/frameSeconds,float(outgoing_->animation->frameCount));
    transition_=std::min(transition_+dt,fadeSeconds);
    const float weight=smooth(transition_/fadeSeconds);
    if(action_)actionTime_+=dt;
    const float actionLength=action_?std::max(frameSeconds,(action_->animation->frameCount-1)*frameSeconds):frameSeconds;
    if(action_&&actionTime_>=actionLength)action_=nullptr;
    const float phase=actionTime_/actionLength;
    if(transition_==fadeSeconds)outgoing_=nullptr;
    pose.resize(base_.size());
    lightWeight_=std::clamp(lightWeight_+(carryLight?1.f:-1.f)*dt/.16f,0.f,1.f);
    for(int i=0;i<int(pose.size());++i){
        float frame=clock_;
        if(motion=="Jump")frame=.45f*(active_->animation->frameCount-1);
        auto local=active_->Sample(i,frame,motion!="Jump");
        if(motion=="Jump"&&parents_[i]<0)local.translation=active_->local[i].translation;
        if(weight<1.f){
            const auto& from=outgoing_?outgoing_->Sample(i,oldClock_,true):start_[i];
            local=blend(from,local,weight);
        }
        base_[i]=local;
        if(action_&&toolArm_[i]){
            auto strike=action_->Sample(i,actionTime_/frameSeconds,false);
            // Keep translations and scale from locomotion, replacing only arm rotations.
            if(firstFrame)gestureStart_[i]=local;
            auto incoming=QuaternionSlerp(gestureStart_[i].rotation,strike.rotation,smooth(phase/.19f));
            local.rotation=QuaternionSlerp(incoming,local.rotation,smooth((phase-.68f)/.32f));
        }
        if(toolArm_[i]&&lightWeight_>0)local=blend(local,lightPose_[i],smooth(lightWeight_));
        displayed_[i]=local;
        pose[i]=parents_[i]<0?local:inModel(local,pose[parents_[i]]);
    }
}
