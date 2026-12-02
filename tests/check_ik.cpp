#include "render/PlayerRig.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

// Exercise the same GLB, probes, IK solver and skinner as the title.
int main(int argc,char** argv) {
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
    auto lifted=idle;
    rig.Contacts(lifted,"Idle",[](Vector3 p){return p.x>0?.04f:0.f;});
    rig.Skin(model,lifted);
    float l=lowest("foot.L"),r=lowest("foot.R");
    std::printf("4 cm step: left sole %.4f m, right sole %.4f m\n",l,r);
    check(std::abs(l-.04f)<.006f && std::abs(r)<.006f,"step contact");
    for(auto [a,b]:{std::pair{"thigh.L","shin.L"},std::pair{"shin.L","foot.L"}})
        check(std::abs(link(lifted,a,b)-link(idle,a,b))<.0001f,"bone length changed");
    for(const std::string clip:{"Prone","Sit"}) {
        auto p=frame(clip);
        rig.Contacts(p,clip,[](Vector3){return .015f;});
        rig.Skin(model,p);
        float palm=lowest("hand.L");
        std::printf("%s: left hand %.4f m on a 1.5 cm floor\n",clip.c_str(),palm);
        check(std::abs(palm-.015f)<.012f,"hand contact");
    }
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
    auto flying=frame("FlyIdle");
    auto original=flying;
    rig.Contacts(flying,"FlyIdle",[](Vector3){return 2.f;});
    for(int i=0;i<model.boneCount;++i)
        check(Vector3Distance(flying[i].translation,original[i].translation)<.00001f,"hover was grounded");
    UnloadModelAnimations(clips,count); UnloadModel(model); CloseWindow();
}
