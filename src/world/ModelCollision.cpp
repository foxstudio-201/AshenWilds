#include "world/VoxelWorld.h"

namespace wilds {
namespace {
struct PackedBox {int8_t x0,y0,z0,x1,y1,z1;};
#include "ModelCollisionData.inc"

CollisionBox rotateBox(CollisionBox box,int turn){
    for(int i=0;i<turn;++i)box={box.z0,box.y0,1-box.x1,box.z1,box.y1,1-box.x0};
    return box;
}
std::vector<CollisionBox> buildBoxes(Block b){
    std::vector<CollisionBox> result;
    if(IsTimberJoint(b)){
        float r=IsRoot(b)?.19f:.14f,mid=IsRoot(b)?.3125f:.4375f;
        CollisionBox core{.5f-r,mid-r,.5f-r,.5f+r,mid+r,.5f+r};
        result.push_back(core);
        for(int side=0;side<6;++side)if(TimberMask(b)&(1<<side)){
            auto arm=core;
            switch(side){
            case 0:arm.x1=1;break; case 1:arm.z0=0;break;
            case 2:arm.x0=0;break; case 3:arm.z1=1;break;
            case 4:arm.y1=1;break; default:arm.y0=0;break;
            }
            result.push_back(arm);
        }
        return result;
    }
    int shape=0,turn=0;
    if(IsTrunk(b))shape=1;
    else if(IsCactus(b)){
        shape=4+CactusShape(b);
        if(IsCactusArm(b))turn=int(b)-int(CactusArm);
    }else if(TreePart(b)){
        int mesh=int(BranchMesh(b));
        shape=mesh>=FirstTreeLink?7+(mesh-FirstTreeLink)/4:2+(mesh-int(Block::BranchE))/4;
        turn=(mesh-int(Block::BranchE))%4;
    }
    for(int i=offsets[shape];i<offsets[shape+1];++i){
        auto p=boxes[i];
        result.push_back(rotateBox({p.x0/16.f,p.y0/16.f,p.z0/16.f,p.x1/16.f,p.y1/16.f,p.z1/16.f},turn));
    }
    return result;
}
}
int FragmentForm(int64_t seed,Cell cell){
    const auto salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^uint32_t(cell.y)*0xc2b2ae35u;
    return int(Hash(cell.x,cell.z,salt^0x783ba139u)%FragmentForms);
}
std::span<const CollisionBox> ModelBoxes(Block b,int form){
    if(b==StoneFragments&&form>=0){
        // Small solitary chips, split stones, and layered piles. All pieces have flat faces.
        static const auto layouts=[]{
            std::array<std::vector<CollisionBox>,FragmentForms> result;
            for(int i=0;i<FragmentForms;++i){
                const uint32_t h=Hash(i,31,0x59ab821du);
                const float width=.68f+(h%45)*.01f,depth=.65f+((h>>8)%52)*.01f;
                const float height=.72f+((h>>16)%60)*.01f;
                const float x=.5f+(int((h>>9)%29)-14)*.01f,z=.5f+(int((h>>20)%29)-14)*.01f;
                auto add=[&](float x0,float y0,float z0,float x1,float y1,float z1){
                    CollisionBox box{x+x0*width/16,y0*height/16,z+z0*depth/16,
                                     x+x1*width/16,y1*height/16,z+z1*depth/16};
                    result[i].push_back(rotateBox(box,(i/4)%4));
                };
                switch(i%4){
                case 0: add(-3,0,-2,3,2,2);break;
                case 1: add(-5,0,-3,0,3,2);add(1,0,-1,4,2,3);break;
                case 2: add(-4,0,-3,2,2.5f,2);add(-3,2.5f,-2,1,4,1);add(2,0,3,5,1.5f,5);break;
                case 3: add(-5,0,-3,-1,3,1);add(0,0,-3,5,2,1);add(-2,0,2,2,2,5);add(-4,3,-2,-2,4,0);break;
                }
            }
            return result;
        }();
        return layouts[form];
    }
    static const auto models=[]{
        std::array<std::vector<CollisionBox>,int(StoneFragments)+1> shapes;
        for(int i=0;i<=int(StoneFragments);++i)if(ModelCollider(Block(i)))shapes[i]=buildBoxes(Block(i));
        return shapes;
    }();
    return models[int(b)];
}
float ModelSurface(Block b,float x,float z,bool bottom,int form){
    float result=bottom?100.f:-100.f;
    for(const auto& box:ModelBoxes(b,form)){
        if(x<box.x0||x>=box.x1||z<box.z0||z>=box.z1)continue;
        result=bottom?std::min(result,box.y0):std::max(result,box.y1);
    }
    return std::abs(result)==100.f?0.f:result;
}
}
