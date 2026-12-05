#include "render/DragonTail.h"
#include "world/VoxelWorld.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
Vector3 direction(Vector3 v,Matrix rotation){
    return {rotation.m0*v.x+rotation.m4*v.y+rotation.m8*v.z,
            rotation.m1*v.x+rotation.m5*v.y+rotation.m9*v.z,
            rotation.m2*v.x+rotation.m6*v.y+rotation.m10*v.z};
}
Quaternion limitJoint(Quaternion rotation,int depth){
    float halfAngle=.5f*(25.f+std::min(depth,5))*DEG2RAD;
    rotation=QuaternionNormalize(rotation);
    if(rotation.w<0)rotation=QuaternionScale(rotation,-1.f);
    if(rotation.w>=std::cos(halfAngle))return rotation;
    auto axis=Vector3Normalize({rotation.x,rotation.y,rotation.z});
    auto v=Vector3Scale(axis,std::sin(halfAngle));
    return {v.x,v.y,v.z,std::cos(halfAngle)};
}
Quaternion swingBetween(Vector3 from,Vector3 to,Vector3 up){
    if(Vector3DotProduct(from,to)<-.999999f)return QuaternionFromAxisAngle(up,PI);
    return QuaternionFromVector3ToVector3(from,to);
}
Quaternion tailFrame(Vector3 axis,Vector3 up){
    auto right=Vector3CrossProduct(up,axis);
    if(Vector3LengthSqr(right)<1.e-10f)right=Vector3Perpendicular(axis);
    right=Vector3Normalize(right);
    up=Vector3CrossProduct(axis,right);
    Matrix basis=MatrixIdentity();
    basis.m0=right.x;basis.m1=right.y;basis.m2=right.z;
    basis.m4=up.x;basis.m5=up.y;basis.m6=up.z;
    basis.m8=axis.x;basis.m9=axis.y;basis.m10=axis.z;
    return QuaternionFromMatrix(basis);
}
Quaternion jointRotation(Vector3 rest,Vector3 up,Vector3 target,Vector3 oldAxis,Vector3 oldUp,float retain,int depth){
    auto swing=swingBetween(rest,target,up);
    auto swungUp=Vector3RotateByQuaternion(up,swing);
    auto carried=Vector3RotateByQuaternion(oldUp,swingBetween(oldAxis,target,oldUp));
    float roll=std::atan2(Vector3DotProduct(target,Vector3CrossProduct(swungUp,carried)),Vector3DotProduct(swungUp,carried));
    return limitJoint(QuaternionMultiply(QuaternionFromAxisAngle(target,roll*retain),swing),depth);
}
}
void DragonTail::Step(std::vector<Matrix>& pose,const std::vector<TailSocket>& sockets,Matrix body,Vector3 origin,
                      Vector3 wind,double age,float size,const VoxelWorld& world,bool cruising,float flare){
    float dt=float(age-age_);
    bool reset=age_<0||dt<0||dt>.35f||Vector3DistanceSqr(origin,origin_)>100||driver_.size()!=pose.size();
    if(reset){
        links_.clear();driver_.assign(pose.size(),-1);
        for(int i=0;i<int(pose.size());++i){
            int parent=sockets[i].parent<0?-1:driver_[sockets[i].parent];
            driver_[i]=parent;
            if(Vector3LengthSqr(sockets[i].tip)<=.00001f)continue;
            driver_[i]=int(links_.size());
            links_.push_back({i,parent,parent<0?0:links_[parent].depth+1});
        }
        dt=0;
    }
    body.m12=body.m13=body.m14=0;
    Matrix inverse=MatrixInvert(body);
    auto shift=Vector3Subtract(origin_,origin);
    if(reset||!cruising)flightPath_.clear();
    if(cruising&&(flightPath_.empty()||Vector3DistanceSqr(origin,flightPath_.front())>.04f*size*size)){
        flightPath_.push_front(origin);
        if(flightPath_.size()>96)flightPath_.pop_back();
    }
    // Read tangents by distance travelled. A long tail reaches the bottom of
    // the pull-up later than a short one, at any speed or animation frame rate.
    auto coursePoint=[&](float back,Vector3& result){
        auto newer=origin;
        for(const auto& older:flightPath_){
            const float span=Vector3Distance(newer,older);
            if(span>.0001f&&back<=span){
                result=Vector3Lerp(newer,older,back/span);return true;
            }
            back-=span;newer=older;
        }
        return false;
    };
    const float speed=dt>0?Vector3Length(shift)/dt:0.f;
    const float courseWeight=cruising?std::clamp(flare,0.f,1.f)*std::clamp((speed-2.f)/5.f,0.f,1.f):0.f;
    const auto backward=Vector3Normalize(direction({0,0,1},body));
    for(auto& link:links_){
        auto m=MatrixMultiply(pose[link.bone],body);
        auto local=sockets[link.bone].tip;
        auto segment=direction(local,m);
        float length=Vector3Length(segment);
        auto axis=length>1.e-6f?Vector3Scale(segment,1.f/length):Vector3RotateByQuaternion({0,0,1},reset?QuaternionIdentity():link.to.rotation);
        auto up=direction(std::abs(local.y)<.85f*Vector3Length(local)?Vector3{0,1,0}:Vector3{1,0,0},m);
        link.from=link.to;
        link.to={{m.m12,m.m13,m.m14},tailFrame(axis,up),length};
        link.courseAxis={};
        if(courseWeight>.001f){
            float from=link.parent<0?std::max(0.f,Vector3DotProduct(link.to.pivot,backward)):links_[link.parent].distanceBack;
            link.distanceBack=from+length;
            Vector3 near{},far{};
            if(coursePoint(from,near)&&coursePoint(link.distanceBack,far)){
                auto tangent=Vector3Normalize(Vector3Subtract(far,near));
                if(Vector3LengthSqr(tangent)>.5f){
                    // Carry each branch's own direction through the bend on forked tails.
                    auto turn=swingBetween(backward,tangent,Vector3Normalize(direction({0,1,0},body)));
                    link.courseAxis=Vector3RotateByQuaternion(axis,turn);
                }
            }
        }
        if(reset){
            link.from=link.to;link.pivot=link.to.pivot;
            link.tip=Vector3Add(link.pivot,segment);link.axis=axis;
            link.up=Vector3RotateByQuaternion({0,1,0},link.to.rotation);
        }else{
            link.from.pivot=Vector3Add(link.from.pivot,shift);
            link.pivot=Vector3Add(link.pivot,shift);
            link.tip=Vector3Add(link.tip,shift);
        }
    }
    const int steps=std::max(1,int(std::ceil(dt*120.f-.0001f)));
    const float h=dt/steps;
    const auto bodySpeed=dt>0?Vector3ClampValue(Vector3Scale(shift,-1.f/dt),0,35.f*size):Vector3{};
    const Vector3 air=Vector3Add(Vector3Scale(Vector3ClampValue(wind,0,8),1.15f),{0,-2.2f,0});
    for(int step=1;step<=steps;++step){
        float t=float(step)/steps;
        for(auto& link:links_){
            Matrix inherited=link.parent<0?MatrixIdentity():links_[link.parent].correction;
            auto frame=QuaternionSlerp(link.from.rotation,link.to.rotation,t);
            auto pivot=Vector3Transform(Vector3Lerp(link.from.pivot,link.to.pivot,t),inherited);
            auto bindAxis=Vector3RotateByQuaternion({0,0,1},frame);
            auto rest=direction(bindAxis,inherited);
            auto up=direction(Vector3RotateByQuaternion({0,1,0},frame),inherited);
            float length=std::lerp(link.from.length,link.to.length,t);
            float frequency=std::max(7.5f,16.f/(1.f+.18f*link.depth));
            float tension=std::clamp(1.f-Vector3DotProduct(rest,bindAxis),0.f,1.f);
            auto elasticAxis=Vector3Normalize(Vector3Lerp(rest,bindAxis,.60f*tension));
            auto armAtRest=Vector3Scale(elasticAxis,length);
            auto goal=Vector3Add(pivot,armAtRest);
            auto predicted=link.tip;
            if(h>0){
                auto pivotSpeed=Vector3Scale(Vector3Subtract(pivot,link.pivot),1.f/h);
                auto force=Vector3Add(Vector3Scale(Vector3Subtract(goal,link.tip),frequency*frequency),Vector3Scale(air,length));
                float drag=std::exp(-1.55f*frequency*h);
                auto dampingFrame=Vector3Lerp(bodySpeed,pivotSpeed,.18f);
                auto velocity=Vector3Lerp(dampingFrame,link.velocity,drag);
                predicted=Vector3Add(link.tip,Vector3Scale(Vector3Add(velocity,Vector3Scale(force,h)),h));
            }
            auto arm=Vector3Subtract(predicted,pivot);
            auto target=Vector3LengthSqr(arm)>1.e-10f?Vector3Normalize(arm):rest;
            if(Vector3LengthSqr(link.courseAxis)>.5f){
                // A loaded tail is streamed behind the hips. A rapidly moving
                // socket must not fling its child past the course on the next step.
                auto streamed=Vector3Normalize(Vector3Lerp(link.axis,link.courseAxis,-std::expm1(-frequency*h)));
                target=Vector3Normalize(Vector3Lerp(target,streamed,courseWeight));
            }
            float retain=std::exp(-.75f*frequency*h);
            auto rotation=jointRotation(rest,up,target,link.axis,link.up,retain,link.depth);
            auto axis=Vector3RotateByQuaternion(rest,rotation);
            auto tip=Vector3Add(pivot,Vector3Scale(axis,length));
            auto at=Vector3Add(origin,tip);
            float clearance=sockets[link.bone].clearance*size;
            int x=int(std::floor(at.x)),z=int(std::floor(at.z)),y=int(std::floor(at.y-clearance));
            auto b=world.BodyMaterial(x,y,z);
            bool contact=false;
            if(IsSolid(b)&&length>.0001f){
                float floor=y+BlockSurface(b,at.x-x,at.z-z)+clearance;
                if(floor>at.y){
                    float lift=std::clamp((floor-origin.y-pivot.y)/length,-1.f,1.f);
                    float flat=std::hypot(axis.x,axis.z);
                    if(flat>.0001f){
                        float lateral=std::sqrt(std::max(0.f,1-lift*lift))/flat;
                        rotation=jointRotation(rest,up,{axis.x*lateral,lift,axis.z*lateral},link.axis,link.up,retain,link.depth);
                        axis=Vector3RotateByQuaternion(rest,rotation);
                        tip=Vector3Add(pivot,Vector3Scale(axis,length));
                    }
                    contact=true;
                }
            }
            if(h>0){
                link.velocity=Vector3Scale(Vector3Subtract(tip,link.tip),1.f/h);
                if(contact)link.velocity.y=std::max(0.f,link.velocity.y);
            }
            link.tip=tip;link.pivot=pivot;link.axis=axis;
            link.up=Vector3RotateByQuaternion(up,rotation);
            auto change=QuaternionToMatrix(rotation);
            auto offset=Vector3Subtract(pivot,direction(pivot,change));
            change.m12=offset.x;change.m13=offset.y;change.m14=offset.z;
            link.correction=MatrixMultiply(inherited,change);
        }
    }
    for(size_t i=0;i<pose.size();++i){
        if(driver_[i]<0)continue;
        auto m=MatrixMultiply(MatrixMultiply(pose[i],body),links_[driver_[i]].correction);
        pose[i]=MatrixMultiply(m,inverse);
    }
    origin_=origin;age_=age;
}
}
