#include "render/PlayerRig.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

// Exercise the same GLB, probes, IK solver and skinner as the title.
int main(int argc,char** argv) try {
    if(argc!=2) return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(96,96,"Rig test");
    Model model=LoadModel(argv[1]);
    int count=0;
    auto clips=LoadModelAnimations(argv[1],&count);
    auto joint=[&](const std::string& name){
        for(int i=0;i<model.boneCount;++i) if(name==model.bones[i].name) return i;
        throw std::runtime_error("Missing joint: "+name);
    };
    PlayerRig rig;
    rig.Bind(model);
    auto frame=[&](const std::string& name) {
        for(int i=0;i<count;++i) if(name==clips[i].name)
            return std::vector<Transform>(clips[i].framePoses[0],clips[i].framePoses[0]+clips[i].boneCount);
        throw std::runtime_error("Missing clip: "+name);
    };
    auto lowest=[&](const std::string& jointName) {
        int parent=joint(jointName);
        float y=1e6f;
        for(int m=0;m<model.meshCount;++m) {
            auto& mesh=model.meshes[m];
            for(int v=0;v<mesh.vertexCount;++v) {
                int b=mesh.boneIds[v*4];
                while(b>=0 && b!=parent) b=model.bones[b].parent;
                if(b==parent) y=std::min(y,mesh.animVertices[v*3+1]);
            }
        }
        return y;
    };
    auto link=[&](const std::vector<Transform>& p,const std::string& a,const std::string& b) {
        return Vector3Distance(p[joint(a)].translation,p[joint(b)].translation);
    };
    auto check=[](bool valid,const char* what){if(!valid) throw std::runtime_error(what);};
    auto idle=frame("Idle");
    std::vector<Transform> bind(model.bindPose,model.bindPose+model.boneCount);
    auto eyeSurfaceCenter=[&](int bone) {
        BoundingBox box{{1e6f,1e6f,1e6f},{-1e6f,-1e6f,-1e6f}};
        for(int m=0;m<model.meshCount;++m){
            const auto& mesh=model.meshes[m];
            if(!mesh.boneWeights||!mesh.boneIds)continue;
            for(int v=0;v<mesh.vertexCount;++v){
                const auto* weights=mesh.boneWeights+4*v;
                const int strongest=int(std::max_element(weights,weights+4)-weights);
                if(weights[strongest]<=0||mesh.boneIds[4*v+strongest]!=bone)continue;
                Vector3 point{mesh.vertices[3*v],mesh.vertices[3*v+1],mesh.vertices[3*v+2]};
                box.min=Vector3Min(box.min,point);box.max=Vector3Max(box.max,point);
            }
        }
        check(box.min.x<=box.max.x,"eye surface missing");
        return Vector3Lerp(box.min,box.max,.5f);
    };
    const auto midpoint=Vector3Lerp(eyeSurfaceCenter(joint("eye.L")),eyeSurfaceCenter(joint("eye.R")),.5f);
    const auto bindEye=rig.EyePosition(bind);
    check(bindEye && Vector3Distance(*bindEye,midpoint)<.0001f,"camera socket at bind eye midpoint");
    const int head=joint("head");
    const auto sprint=std::find_if(clips,clips+count,[](const ModelAnimation& clip){return std::string_view(clip.name)=="RunForward";});
    check(sprint!=clips+count,"missing sprint clip");
    const int hands[]{joint("hand.L"),joint("hand.R")};
    auto deviation=[](Quaternion a,Quaternion b){
        return 2.f*std::acos(std::clamp(std::abs(QuaternionNormalize(QuaternionMultiply(a,QuaternionInvert(b))).w),0.f,1.f))*RAD2DEG;
    };
    auto wristRotation=[&](const Transform* pose,int hand){
        return QuaternionMultiply(QuaternionInvert(pose[model.bones[hand].parent].rotation),pose[hand].rotation);
    };
    for(int i=0;i<sprint->frameCount;++i){
        const auto* pose=sprint->framePoses[i];
        // A sprint can pitch the head forward while keeping its heading steady over the stride.
        check(deviation(pose[head].rotation,sprint->framePoses[0][head].rotation)<1.6f,"sprint head follows the torso twist");
        const auto facing=Vector3RotateByQuaternion({0,0,1},QuaternionMultiply(pose[head].rotation,QuaternionInvert(bind[head].rotation)));
        check(std::abs(std::atan2(facing.x,facing.z))*RAD2DEG<1.f,"sprint gaze points sideways");
        for(int hand:hands){
            const auto local=wristRotation(pose,hand);
            // The forward hand flexes 28.6 degrees in the authored Male1 contact pose.
            check(deviation(local,wristRotation(bind.data(),hand))<30.f,"sprint wrist exceeds its authored range");
            const auto* previous=sprint->framePoses[(i+sprint->frameCount-1)%sprint->frameCount];
            check(deviation(local,wristRotation(previous,hand))<4.f,"sprint wrist snaps between frames");
        }
    }
    for(const char* clip:{"RunForward","Crouch","SwimFast","DiveDown"}){
        auto moving=frame(clip);
        const auto eye=rig.EyePosition(moving);
        const auto turn=QuaternionMultiply(moving[head].rotation,QuaternionInvert(bind[head].rotation));
        const auto expected=Vector3Add(moving[head].translation,
            Vector3RotateByQuaternion(Vector3Subtract(midpoint,bind[head].translation),turn));
        check(eye && Vector3Distance(*eye,expected)<.0001f,"camera lost animated head");
        rig.Blink();
        rig.Face(moving,.08f,.08f,{1,-1});
        check(Vector3Distance(*eye,*rig.EyePosition(moving))<.0001f,"gaze or blink displaced camera");
    }
    auto rest=idle;
    const int chestLeft=joint("breast.L"),chestRight=joint("breast.R"),spine=joint("spine_02");
    rig.Body(rest,true,{.65f,1.35f},0,0);
    check(std::abs(rest[chestLeft].scale.x-.65f)<.001f && std::abs(rest[chestRight].scale.x-1.35f)<.001f,"independent chest sizes");
    auto moving=idle;
    rig.Body(moving,true,{1,1},1.f/60.f,.45f);
    const float lag=Vector3Distance(moving[chestLeft].translation,idle[chestLeft].translation);
    check(lag>.0001f && lag<=.0181f && Vector3Distance(moving[spine].translation,idle[spine].translation)<1e-6f,"isolated damped chest movement");
    for(int i=0;i<120;++i){moving=idle;rig.Body(moving,true,{1,1},1.f/60.f,.45f);}
    check(Vector3Distance(moving[chestLeft].translation,idle[chestLeft].translation)<1e-4f,"spring did not settle");
    rig.Body(moving,false,{1,1},0,0);
    check(moving[chestRight].scale.x<.002f && moving[joint("chest_wrap")].scale.x<.002f,"male body");
    for(float step:{.50f,.19f}){
        auto gait=idle;
        for(int i=0;i<90;++i){
            gait=idle;
            rig.GroundLegs(gait,0.f,1.f/60.f,[&](Vector3 p){return p.x>0?0.f:-step;});
        }
        const auto hip=gait[joint("thigh.L")].translation,knee=gait[joint("shin.L")].translation,ankle=gait[joint("foot.L")].translation;
        auto axis=Vector3Normalize(Vector3Subtract(ankle,hip));
        auto lateral=Vector3Subtract(knee,hip);
        lateral=Vector3Subtract(lateral,Vector3Scale(axis,Vector3DotProduct(axis,lateral)));
        check(lateral.z>0.f&&std::abs(lateral.x)<.08f,"raised knee bent inward instead of forward");
        float flex=Vector3Angle(Vector3Subtract(knee,hip),Vector3Subtract(ankle,knee));
        check(flex<=158.1f*DEG2RAD,"knee exceeded its hinge limit");
        rig.Skin(model,gait);
        std::printf("step %.3f soles %.4f %.4f, thigh %.4f, shin %.4f, knee angle %.1f\n",step,lowest("foot.L"),lowest("foot.R"),link(gait,"thigh.L","shin.L"),link(gait,"shin.L","foot.L"),flex*RAD2DEG);
        check(std::abs(lowest("foot.L"))<.015f&&std::abs(lowest("foot.R")+step)<.015f,"independent gameplay sole heights");
        check(std::abs(link(gait,"thigh.L","shin.L")-link(idle,"thigh.L","shin.L"))<.0001f,"ground IK stretched leg");
    }
    auto lifted=idle;
    rig.Contacts(lifted,"Idle",[](Vector3 p){return p.x>0?.04f:0.f;});
    rig.Skin(model,lifted);
    float l=lowest("foot.L"),r=lowest("foot.R");
    std::printf("4 cm step: left sole %.4f m, right sole %.4f m\n",l,r);
    check(std::abs(l-.04f)<.006f && std::abs(r)<.006f,"step contact");
    for(auto [a,b]:{std::pair{"thigh.L","shin.L"},std::pair{"shin.L","foot.L"}})
        check(std::abs(link(lifted,a,b)-link(idle,a,b))<.0001f,"bone length changed");
    for(int c=0;c<count;++c) {
        std::string name=clips[c].name;
        if(name!="Crouch" && name!="CrouchWalk") continue;
        bool raised[2]{};
        float highestSupport=0,lowestKnee=10;
        for(int i=0;i<clips[c].frameCount;++i) {
            auto* data=clips[c].framePoses[i];
            std::vector<Transform> p(data,data+model.boneCount);
            rig.Contacts(p,name,[](Vector3){return 0.f;});
            rig.Skin(model,p);
            float left=lowest("foot.L"),right=lowest("foot.R");
            highestSupport=std::max(highestSupport,std::min(left,right));
            lowestKnee=std::min({lowestKnee,p[joint("shin.L")].translation.y,p[joint("shin.R")].translation.y});
            check(std::min(left,right)>-.003f,"sole penetrated floor");
            if(name=="Crouch") check(std::max(left,right)<.005f,"both feet must support crouch");
            raised[0]|=left>.065f && right<.005f;
            raised[1]|=right>.065f && left<.005f;
        }
        check(highestSupport<.005f && lowestKnee>.25f,"crouch support moved onto knee");
        if(name=="CrouchWalk") check(raised[0] && raised[1],"missing alternating crouch steps");
        std::printf("%s: %d frames, maximum planted sole height %.4f m, minimum knee height %.4f m\n",
                    name.c_str(),clips[c].frameCount,highestSupport,lowestKnee);
    }
    for(const char* name:{"FlyIdle","Fly","FlyUp","FlyDown","FlyLeft","FlyRight","FlyBackward","Fall",
                          "TreadWater","SwimUp","SwimBack","SwimSlow","SwimFast","DiveDown"}){
        auto pose=frame(name);
        auto original=pose;
        rig.Contacts(pose,name,[](Vector3){return 2.f;});
        for(int i=0;i<model.boneCount;++i)
            check(Vector3Distance(pose[i].translation,original[i].translation)<.00001f,"aerial or swimming pose was grounded");
    }
    UnloadModelAnimations(clips,count); UnloadModel(model); CloseWindow();
    return 0;
} catch(const std::exception& error){
    std::fprintf(stderr,"FAIL: %s\n",error.what());
    return 1;
}
