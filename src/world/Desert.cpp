#include "world/VoxelWorld.h"
#include "world/Ecology.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
float walkableFloor(const VoxelWorld& w,int x,int z,float feet){
    const int high=std::min(w.TopY(),int(std::floor(feet+.51f)));
    for(int y=high;y>=std::max(w.FloorY(),high-3);--y){
        const float height=SolidHeight(w.Get(x,y,z));
        if(height>0)return y+height;
    }
    return float(high-3);
}
}

void VoxelWorld::SeedTumbleweeds(){
    constexpr int sector=24;
    int sx=int(std::floor(player.x/sector)),sz=int(std::floor(player.z/sector));
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        int gx=sx+dx,gz=sz+dz;
        auto h=Hash(gx,gz,uint32_t(recipe.seed)+859);
        int x=gx*sector+3+int((h>>4)%18),z=gz*sector+3+int((h>>16)%18);
        if(!Explored(x,z)||!Inside(x,0,z))continue;
        const auto home=Key(x,0,z);
        if(tumbleweedSites_.contains(home))continue;
        const auto c=At(x,z);
        if(c.habitat!=Habitat::Desert||Water(x,c.height+1,z)||Get(x,c.height,z)!=Block::Sand)continue;
        Block cover=Get(x,c.height+1,z);
        if(IsSolid(cover)&&!IsSlab(cover))continue;
        tumbleweedSites_.insert(home);
        tumbleweeds_.push_back({home,x+.5f,c.height+1+SolidHeight(cover),z+.5f,float(h%628)*.01f});
    }
}
bool VoxelWorld::BreakTumbleweed(int64_t home){
    auto found=std::find_if(tumbleweeds_.begin(),tumbleweeds_.end(),[&](const Tumbleweed& t){return t.home==home;});
    if(found==tumbleweeds_.end())return false;
    Drop({int(std::floor(found->x)),int(std::floor(found->y)),int(std::floor(found->z))},StickItem);
    tumbleweeds_.erase(found);
    return true;
}
bool VoxelWorld::HarvestCactus(Cell p){
    if(Get(p.x,p.y,p.z)!=FruitingCrown||!Set(p,CactusCrown))return false;
    Drop(p,CactusFruit);
    return true;
}
void VoxelWorld::StepDesert(float dt){
    if(dt<=0)return;
    if((desertPulse_-=dt)<=0){SeedTumbleweeds();desertPulse_=2.f;}
    fruitClock_+=dt;
    if(fruitClock_>=45.f){
        fruitClock_=std::fmod(fruitClock_,45.f);
        const int cx=int(std::floor(player.x/Chunk)),cz=int(std::floor(player.z/Chunk));
        for(int z=cz-2;z<=cz+2;++z)for(int x=cx-2;x<=cx+2;++x){
            for(auto key:Extras({x,z})){
                Cell p=Decode(key);
                if(Hash(p.x+p.y,p.z,uint32_t(recipe.seed))%3==0&&Get(p.x,p.y,p.z)==FloweringCrown)Set(p,FruitingCrown);
            }
        }
    }
    for(auto& t:tumbleweeds_){
        if(std::abs(t.x-player.x)>55||std::abs(t.z-player.z)>55)continue;
        const float gust=1.6f+.6f*std::sin(float(std::fmod(dayTime,10000.))*1.55f-t.x*.43f-t.z*.29f);
        float left=std::min(.25f,dt);
        while(left>.00001f){
            const float step=std::min(left,1.f/30);left-=step;
            float dx=WindX*gust*step,dz=WindZ*gust*step,oldX=t.x,oldZ=t.z;
            auto clear=[&](float xx,float zz){
                const int x=int(std::floor(xx)),z=int(std::floor(zz));
                const auto floor=walkableFloor(*this,x,z,t.y);
                return Explored(x,z)&&floor<=t.y+.51f&&!Water(x,int(std::floor(floor)),z)&&
                       !IsSolid(Get(x,int(std::floor(std::max(t.y,floor)+.76f)),z));
            };
            if(clear(t.x+dx,t.z))t.x+=dx;
            if(clear(t.x,t.z+dz))t.z+=dz;
            const float ground=walkableFloor(*this,int(std::floor(t.x)),int(std::floor(t.z)),t.y);
            t.fall=std::max(-16.f,t.fall-12.f*step);
            t.y=std::max(ground,t.y+t.fall*step);
            if(t.y<=ground+.001f)t.fall=0;
            t.roll=std::fmod(t.roll+std::hypot(t.x-oldX,t.z-oldZ)/.4f,6.2831853f);
        }
    }
}
}
