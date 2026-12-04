#pragma once
#include "world/VoxelWorld.h"
#include "render/HeldPoseProfile.h"
#include "raymath.h"

namespace wilds {
enum class HeldView { World, FirstPerson };

inline Matrix HeldItemPose(Block item,Matrix palm,float facing,HeldView view,HeldPoseOffset adjustment){
    const bool close=view==HeldView::FirstPerson;
    Vector3 anchor{.36f,IsSlab(item)?.16f:.27f,.44f};
    float size=close?.285f:.30f;
    Matrix orientation=MatrixMultiply(MatrixRotateY(.48f),MatrixRotateX(.40f));
    if(const auto* tool=ToolFor(item)){
        anchor={.5f,.25f,.5f};
        if(item==DragonStaff)anchor={.476f,.184f,.5f}; // Center of the spear's angled leather grip.
        size=close?.46f:.72f;
        Matrix wrist=palm;
        wrist.m12=wrist.m13=wrist.m14=0;
        const Vector3 shaft=Vector3Normalize(Vector3Transform({0,.6f,.8f},wrist));
        const Vector3 lateral{std::cos(facing),0,-std::sin(facing)};
        Vector3 edge=Vector3CrossProduct(lateral,shaft);
        if(Vector3LengthSqr(edge)<.0001f){
            const Vector3 forward{std::sin(facing),0,std::cos(facing)};
            edge=Vector3Subtract(forward,Vector3Scale(shaft,Vector3DotProduct(shaft,forward)));
        }
        edge=Vector3Normalize(edge);
        const Vector3 side=Vector3CrossProduct(shaft,edge);
        palm.m0=side.x; palm.m1=side.y; palm.m2=side.z;
        palm.m4=shaft.x; palm.m5=shaft.y; palm.m6=shaft.z;
        palm.m8=edge.x; palm.m9=edge.y; palm.m10=edge.z;
        const bool headAlongX=tool->kind==ToolKind::Pickaxe||(tool->kind==ToolKind::Axe&&item!=StoneAxe);
        orientation=headAlongX?MatrixRotateY(-PI*.5f):MatrixIdentity();
    }else if(IsWoodBucket(item)){
        anchor={.5f,.90f,.5f};
        size=close?.43f:.54f;
        orientation=MatrixRotateX(.25f);
    }else if(IsTorch(item)){
        anchor={.5f,.25f,.5f};
        size=close?.54f:.83f;
        orientation=MatrixRotateX(.18f);
    }else if(IsPlant(item)||IsGear(item)||IsDesertIngredient(item)||RawIndex(item)>=0||ChipIndex(item)>=0||EggFor(item)||IsDragonEgg(item)){
        anchor={.5f,.25f,.5f};
        orientation=MatrixMultiply(MatrixRotateY(.30f),MatrixRotateX(.53f));
    }
    Matrix local=MatrixMultiply(MatrixTranslate(-anchor.x,-anchor.y,-anchor.z),MatrixScale(size,size,size));
    if(adjustment.active)local=MatrixMultiply(local,adjustment.matrix);
    return MatrixMultiply(MatrixMultiply(local,orientation),palm);
}

inline Matrix HeldItemPose(Block item,Matrix palm,float facing,HeldView view=HeldView::World){
    return HeldItemPose(item,palm,facing,view,ItemGripOffset(int(item),view==HeldView::FirstPerson));
}
}
