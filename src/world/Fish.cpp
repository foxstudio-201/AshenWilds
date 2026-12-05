#include "world/VoxelWorld.h"
#include <istream>
#include <ostream>
#include <numbers>

namespace wilds {
namespace {
constexpr float tau=2*std::numbers::pi_v<float>;
constexpr size_t populationLimit=256;
int cell(float x){return static_cast<int>(std::floor(x));}
float deltaAngle(float from,float to){return std::remainder(to-from,tau);}
float range2(float x,float z){return x*x+z*z;}
bool submerged(const VoxelWorld& world,float x,float y,float z){
    int level=cell(y);
    return world.WaterHeight(cell(x),level,cell(z))>y-level+.035f;
}
bool blocked(const VoxelWorld& world,float x,float y,float z){
    return IsSolid(world.Get(cell(x),cell(y),cell(z)));
}
bool wetBody(const VoxelWorld& w,float x,float y,float z,float radius){
    return submerged(w,x,y+radius,z)&&submerged(w,x,y-radius,z);
}
struct Shoalmate {uint32_t id,school;float x,y,z,yaw;};

void chooseWaterGoal(const VoxelWorld& w,Fish& f){
    uint32_t seed=Hash(int(f.id),int(++f.decision),w.recipe.seed);
    auto draw=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;};
    float heading=f.yaw;
    if(f.flee>0)heading=std::atan2(f.x-w.player.x,w.player.z-f.z);
    float radius=.065f*f.Growth(),best=-1;
    f.goal={f.x,f.y,f.z};
    for(int candidate=0;candidate<9;++candidate){
        float spread=candidate<4?(f.flee>0?.55f:1.25f):3.14f;
        float angle=heading+(2*draw()-1)*spread;
        float pitch=candidate%3==2?0:(2*draw()-1)*.72f;
        float dx=std::sin(angle)*std::cos(pitch),dy=std::sin(pitch),dz=-std::cos(angle)*std::cos(pitch);
        float distance=1.6f+draw()*3.4f;
        float clearance=0;
        for(float s=.35f;s<=distance;s+=.35f){
            if(!wetBody(w,f.x+dx*s,f.y+dy*s,f.z+dz*s,radius))break;
            clearance=s;
        }
        float score=clearance/(1+.15f*std::abs(deltaAngle(heading,angle)));
        if(score>best){best=score;f.goal={f.x+dx*clearance,f.y+dy*clearance,f.z+dz*clearance};}
        if(clearance>2.1f&&candidate<4)break;
    }
    f.goalTime=best>.5f?2.1f+3.2f*draw():.45f+.5f*draw();
    f.pace=.53f+draw()*.78f;
}

void swim(const VoxelWorld& w,Fish& f,std::span<const Shoalmate> school,float dt){
    float radius=.065f*f.Growth();
    f.goalTime-=dt;
    if(f.goalTime<=0)chooseWaterGoal(w,f);
    float dx=f.goal[0]-f.x,dy=f.goal[1]-f.y,dz=f.goal[2]-f.z;
    float distance=std::hypot(dx,dy,dz);
    if(distance<.42f)f.goalTime=std::min(f.goalTime,.40f);
    float inv=1.f/std::max(.25f,distance);
    dx*=inv;dy*=inv;dz*=inv;
    float cx=0,cy=0,cz=0,ax=0,az=0;int count=0;
    for(const auto& p:school){
        if(p.school!=f.school||p.id==f.id)continue;
        float x=p.x-f.x,y=p.y-f.y,z=p.z-f.z;
        float d2=x*x+y*y+z*z;
        if(d2>64)continue;
        if(d2<.95f){
            float force=(.95f-d2)/(.11f+d2);
            dx-=force*x;dy-=force*y;dz-=force*z;
        }
        cx+=x;cy+=y;cz+=z;ax+=std::sin(p.yaw);az-=std::cos(p.yaw);++count;
    }
    if(count&&f.flee<=0){
        float spread=std::hypot(cx,cy,cz)/count;
        float gather=std::clamp((spread-2.4f)*.06f,0.f,.24f)/count;
        dx+=cx*gather+.1f*ax/count;dy+=cy*gather;dz+=cz*gather+.1f*az/count;
    }
    float desiredYaw=std::hypot(dx,dz)>.025f?std::atan2(dx,-dz):f.yaw;
    float desiredPitch=std::clamp(std::atan2(dy,std::max(.01f,std::hypot(dx,dz))),-.82f,.82f);
    float turn=(f.flee>0?3.8f:1.65f)*dt;
    f.yaw=std::remainder(f.yaw+std::clamp(deltaAngle(f.yaw,desiredYaw),-turn,turn),tau);
    f.pitch+=std::clamp(desiredPitch-f.pitch,-turn*.8f,turn*.8f);
    std::array<float,3> nose{std::sin(f.yaw)*std::cos(f.pitch),std::sin(f.pitch),-std::cos(f.yaw)*std::cos(f.pitch)};
    auto fits=[&](const std::array<float,3>& position,float along){
        return wetBody(w,position[0]+nose[0]*along,position[1]+nose[1]*along,position[2]+nose[2]*along,radius);
    };
    const auto& kind=FishKinds[f.species];
    float head=kind.head*f.Growth(),tail=-kind.tail*f.Growth();
    std::array<float,3> pos{f.x,f.y,f.z};
    bool headInWater=fits(pos,head),tailInWater=fits(pos,tail);
    if(!headInWater)f.goalTime=std::min(f.goalTime,.22f);
    auto current=w.Current(cell(f.x),cell(f.y),cell(f.z));
    auto& velocity=f.velocity;
    float relativeSpeed=std::hypot(velocity[0]-current[0],velocity[1]-current[1],velocity[2]-current[2]);
    float cruise=kind.cruise*f.Growth()*(f.flee>0?3.1f:f.pace);
    float thrust=cruise*(1.3f+.65f*cruise)*std::clamp(distance/.55f,.05f,1.f);
    for(int k=0;k<3;++k)
        velocity[k]+=dt*(nose[k]*thrust-(1.3f+.65f*relativeSpeed)*(velocity[k]-current[k]));
    // Resolve each axis independently so a fish can glide along a bank or the surface.
    for(int k=0;k<3;++k){
        float before=pos[k];pos[k]+=dt*velocity[k];
        if(!fits(pos,0)||(headInWater&&!fits(pos,head))||(tailInWater&&!fits(pos,tail))){
            pos[k]=before;velocity[k]=0;f.goalTime=std::min(f.goalTime,.18f);
        }
    }
    f.x=pos[0];f.y=pos[1];f.z=pos[2];
    f.speed=std::hypot(velocity[0],velocity[1],velocity[2]);
}
Fish makeFish(uint32_t id,uint32_t school,int species,int variant,float x,float y,float z,uint32_t seed,bool adult){
    Fish f;
    auto entropy=Hash(int(id),int(school),seed);
    f.id=id;f.school=school;f.species=species;f.variant=variant;f.female=(entropy&1)!=0;
    f.x=x;f.y=y;f.z=z;f.health=f.MaxHealth();f.age=adult?180.f:0.f;
    f.yaw=float(entropy>>8)/16777216.f*tau;f.phase=float((entropy>>2)%256)/256*tau;
    f.heading.fill(f.yaw);
    return f;
}
}

void VoxelWorld::PopulateFish(){
    if(player.y>TopY()+8||player.y<FloorY()-4)return;
    int local=0;
    for(const auto& f:fish)if(range2(player.x-f.x,player.z-f.z)<32*32&&std::abs(player.y-f.y)<32)++local;
    if(local>=27)return;
    // Wild adults far outside the active area make room for newly visited waters.
    if(fish.size()+8>=populationLimit)
        std::erase_if(fish,[&](const Fish& f){return f.age>=180&&f.gestation==0&&range2(f.x-player.x,f.z-player.z)>112*112;});
    if(fish.size()+8>=populationLimit)return;
    auto roll=[&](){return Hash(int(++fishRoll_),int(nextFish_),recipe.seed);};
    for(int attempt=0;attempt<18;++attempt){
        int radius=attempt<5?6:25;
        int x=cell(player.x)+int(roll()%(radius*2+1))-radius;
        int z=cell(player.z)+int(roll()%(radius*2+1))-radius;
        int y=cell(player.y);
        // Sample both natural water tables and water placed above or below sea level.
        std::array<int,5> levels{y+int(roll()%7)-3,y-1,SeaCell()-int(roll()%3),At(x,z).height+1,ColumnRoofBound(x,z)};
        auto it=std::find_if(levels.begin(),levels.end(),[&](int h){return std::abs(h-y)<32&&Water(x,h,z)>=Full/2;});
        if(it==levels.end())continue;
        if(std::any_of(fish.begin(),fish.end(),[&](const Fish& f){return range2(f.x-x,f.z-z)<36&&std::abs(f.y-*it)<4;}))continue;
        uint32_t school=nextFish_;
        int species=int(roll()%FishKinds.size()),count=roll()%4==0?1+int(roll()%2):3+int(roll()%5);
        float direction=float(roll()%628)*.01f;
        for(int i=0;i<count;++i){
            float sx=x+.5f,sy=*it+.26f,sz=z+.5f;
            if(i){
                sx+=(int(roll()%201)-100)*.022f;sz+=(int(roll()%201)-100)*.022f;
                sy+=(int(roll()%101)-50)*.009f;
            }
            if(!submerged(*this,sx,sy,sz))continue;
            int skin=int(roll()%FishKinds[species].skins);
            auto f=makeFish(nextFish_++,school,species,skin,sx,sy,sz,recipe.seed,true);
            f.yaw=std::remainder(direction+float(int(roll()%121)-60)*.015f,tau);
            f.heading.fill(f.yaw);fish.push_back(f);
        }
        return;
    }
}

bool VoxelWorld::HatchFishItem(MobSpecies species,Cell space){
    float height=WaterHeight(space.x,space.y,space.z);
    if(height<.22f||fish.size()>=populationLimit)return false;
    float x=space.x+.5f,y=space.y+.5f*height,z=space.z+.5f;
    auto found=std::find_if(FishKinds.begin(),FishKinds.end(),[&](const auto& k){return k.mob==species;});
    if(found==FishKinds.end())return false;
    int kind=int(found-FishKinds.begin());
    uint32_t school=nextFish_;float nearest=25;
    for(const auto& p:fish){
        float d2=range2(x-p.x,z-p.z)+(y-p.y)*(y-p.y);
        if(d2<.075f)return false;
        if(p.species==kind&&!p.stranded&&d2<nearest){nearest=d2;school=p.school;}
    }
    uint32_t id=nextFish_++;
    fish.push_back(makeFish(id,school,kind,Hash(int(id),kind,recipe.seed)%found->skins,x,y,z,recipe.seed,true));
    return true;
}

void VoxelWorld::StepFish(float dt){
    constexpr float step=1.f/30;
    fishStep_+=std::clamp(dt,0.f,.33f);
    while(fishStep_+1.e-7f>=step){TickFish(step);fishStep_-=step;}
}

void VoxelWorld::TickFish(float dt){
    fishSpawn_-=dt;
    if(fishSpawn_<=0){fishSpawn_=2.4f;PopulateFish();}
    fishBreed_-=dt;
    bool breed=fishBreed_<=0;
    if(breed)fishBreed_=3.f;
    std::vector<Fish> newborn;
    auto hatch=[&](int species,int variant,uint32_t school,float x,float y,float z,int count){
        for(int i=0;i<count&&fish.size()+newborn.size()<populationLimit;++i){
            uint32_t id=nextFish_++;
            newborn.push_back(makeFish(id,school,species,variant,x,y,z,recipe.seed,false));
        }
    };
    for(auto& roe:fishRoe){
        if(range2(roe.x-player.x,roe.z-player.z)>80*80)continue;
        if(!submerged(*this,roe.x,roe.y,roe.z)){roe.count=0;continue;}
        roe.remaining-=dt;
        if(roe.remaining<=0){hatch(roe.species,roe.variant,roe.school,roe.x,roe.y,roe.z,roe.count);roe.count=0;}
    }
    std::erase_if(fishRoe,[](const FishRoe& roe){return roe.count==0;});
    std::vector<Shoalmate> neighbours;
    neighbours.reserve(fish.size());
    for(const auto& p:fish)if(!p.stranded&&range2(p.x-player.x,p.z-player.z)<=88*88)
        neighbours.push_back({p.id,p.school,p.x,p.y,p.z,p.yaw});
    for(auto& f:fish){
        if(range2(f.x-player.x,f.z-player.z)>80*80)continue;
        bool wet=submerged(*this,f.x,f.y,f.z);
        f.stranded=!wet;
        f.age=std::min(864000.f,f.age+dt);
        f.flee=std::max(0.f,f.flee-dt);
        f.breedingRest=std::max(0.f,f.breedingRest-dt);
        f.landBlend+=(float(!wet)-f.landBlend)*(1-std::exp(-7*dt));
        f.escapeBlend+=(float(wet&&f.flee>0)-f.escapeBlend)*(1-std::exp(-5*dt));
        f.phase=std::fmod(f.phase+dt*(wet?(4.6f+2.8f*f.speed):9.f),tau);
        const auto gene=Hash(int(f.id),int(f.school),recipe.seed);
        if(!wet){
            f.velocity={};f.speed=0;f.goalTime=0;f.pitch*=std::exp(-4*dt);
            f.airDamage+=dt;
            if(f.airDamage>=2){f.airDamage-=2;f.health--;}
            f.hop-=dt;
            float radius=.085f*f.Growth();
            bool landed=blocked(*this,f.x,f.y-radius-.045f,f.z);
            if(landed&&f.hop<=0){
                f.verticalSpeed=1.7f+.55f*std::sin(f.phase);
                f.hop=.65f+float(gene%41)*.01f;
                f.yaw=std::remainder(f.yaw+.7f*std::cos(f.phase+f.id),tau);
            }
            f.verticalSpeed-=9.f*dt;
            float y=f.y+dt*f.verticalSpeed;
            if(f.verticalSpeed<0&&blocked(*this,f.x,y-radius,f.z)){
                y=std::floor(y-radius)+1+radius;f.verticalSpeed=0;
            }else if(f.verticalSpeed>0&&blocked(*this,f.x,y+radius,f.z)){
                y=f.y;f.verticalSpeed=0;
            }
            float slide=std::abs(f.verticalSpeed)>.1f?.53f:0;
            float x=f.x+std::sin(f.yaw)*slide*dt,z=f.z-std::cos(f.yaw)*slide*dt;
            if(!blocked(*this,x,y,z)){f.x=x;f.z=z;}
            f.y=y;
        }else{
            f.airDamage=0;f.verticalSpeed=0;
            swim(*this,f,neighbours,dt);
            if(f.gestation>0){
                f.gestation-=dt;
                if(f.gestation<=0){f.gestation=0;hatch(1,f.variant,f.school,f.x,f.y,f.z,2+int(gene%3));}
            }
            bool season=SeasonIndex()==FishKinds[f.species].breedingSeason;
            if(breed&&season&&f.female&&f.age>=180&&f.breedingRest<=0&&f.flee==0&&fishRoe.size()<40&&fish.size()+newborn.size()<populationLimit-5){
                auto mate=std::find_if(fish.begin(),fish.end(),[&](const Fish& m){
                    return !m.female&&m.species==f.species&&m.health>0&&m.age>=180&&m.breedingRest<=0&&m.flee==0&&
                           std::abs(f.y-m.y)<1.5f&&range2(f.x-m.x,f.z-m.z)<6.25f&&submerged(*this,m.x,m.y,m.z);
                });
                if(mate!=fish.end()){
                    f.breedingRest=mate->breedingRest=150.f+float(gene%90);
                    if(FishKinds[f.species].laysEggs)fishRoe.push_back({f.x,f.y,f.z,36.f,f.school,f.variant,2+int(gene%4),f.species});
                    else f.gestation=23.f;
                }
            }
        }
        f.heading[0]=f.yaw;
        f.elevation[0]=f.pitch;
        for(size_t j=1;j<f.heading.size();++j){
            float follow=std::exp(-dt*(9.f-.75f*j));
            float lag=deltaAngle(f.heading[j-1],f.heading[j])*follow;
            f.heading[j]=std::remainder(f.heading[j-1]+std::clamp(lag,-.48f,.48f),tau);
            f.elevation[j]=f.elevation[j-1]+std::clamp((f.elevation[j]-f.elevation[j-1])*follow,-.32f,.32f);
        }
    }
    std::erase_if(fish,[](const Fish& f){return f.health<=0;});
    fish.insert(fish.end(),newborn.begin(),newborn.end());
}

bool VoxelWorld::StrikeFish(uint32_t id,Block tool){
    auto it=std::find_if(fish.begin(),fish.end(),[&](auto& f){return f.id==id;});
    if(it==fish.end()||range2(it->x-player.x,it->z-player.z)>16||std::abs(it->y-player.y)>4)return false;
    DamageMob(it->health,tool,it->x,it->y,it->z,MeleeCritical());
    it->flee=4.5f;it->goalTime=0;
    if(it->health==0)fish.erase(it);
    return true;
}

void VoxelWorld::SaveFish(std::ostream& out) const{
    out<<"fishLife3 "<<nextFish_<<' '<<fishRoll_<<' '<<fish.size()<<' '<<fishRoe.size()<<'\n';
    for(const auto& f:fish)out<<f.id<<' '<<f.school<<' '<<f.species<<' '<<f.variant<<' '<<f.health<<' '<<f.female<<' '
        <<f.x<<' '<<f.y<<' '<<f.z<<' '<<f.yaw<<' '<<f.phase<<' '<<f.age<<' '<<f.flee<<' '<<f.airDamage<<' '
        <<f.breedingRest<<' '<<f.gestation<<' '<<f.pitch<<' '<<f.velocity[0]<<' '<<f.velocity[1]<<' '<<f.velocity[2]<<' '
        <<f.goal[0]<<' '<<f.goal[1]<<' '<<f.goal[2]<<' '<<f.goalTime<<' '<<f.pace<<' '<<f.decision<<'\n';
    for(const auto& r:fishRoe)out<<r.x<<' '<<r.y<<' '<<r.z<<' '<<r.remaining<<' '<<r.school<<' '<<r.variant<<' '<<r.count<<' '<<r.species<<'\n';
}

bool VoxelWorld::ReadFish(std::istream& in,int version){
    size_t count,eggs;
    if(!(in>>nextFish_>>fishRoll_>>count>>eggs)||!nextFish_||count>populationLimit||eggs>40||!fish.empty()||!fishRoe.empty())return false;
    std::set<uint32_t> ids;
    auto place=[](float x,float y,float z){return std::abs(x)<8388608&&std::abs(z)<8388608&&std::abs(y)<10000;};
    for(size_t i=0;i<count;++i){
        Fish f;
        if(!(in>>f.id>>f.school>>f.species>>f.variant>>f.health>>f.female>>f.x>>f.y>>f.z>>f.yaw>>f.phase>>f.age
             >>f.flee>>f.airDamage>>f.breedingRest>>f.gestation)||!f.id||f.id>=nextFish_||!ids.insert(f.id).second||
           !f.school||f.school>=nextFish_||f.species<0||f.species>=int(FishKinds.size())||f.variant<0||f.variant>=FishKinds[f.species].skins||f.health<=0||f.health>f.MaxHealth()||
           !place(f.x,f.y,f.z)||!(std::abs(f.yaw)<=tau+.001f&&f.phase>=0&&f.phase<=tau+.001f&&f.age>=0&&f.age<=864000&&
           f.flee>=0&&f.flee<=4.5f&&f.airDamage>=0&&f.airDamage<=2&&f.gestation>=0&&f.gestation<=23&&f.breedingRest>=0&&f.breedingRest<=240))return false;
        if(version>=2){
            if(!(in>>f.pitch>>f.velocity[0]>>f.velocity[1]>>f.velocity[2]>>f.goal[0]>>f.goal[1]>>f.goal[2]>>f.goalTime>>f.pace>>f.decision)||
               !(std::abs(f.pitch)<=.83f&&f.goalTime>=0&&f.goalTime<=6&&f.pace>=.5f&&f.pace<=1.4f)||
               !place(f.goal[0],f.goal[1],f.goal[2]))return false;
            f.speed=std::hypot(f.velocity[0],f.velocity[1],f.velocity[2]);if(!(f.speed<100))return false;
        }
        f.elevation.fill(f.pitch);f.heading.fill(f.yaw);fish.push_back(f);
    }
    for(size_t i=0;i<eggs;++i){
        FishRoe r;
        if(!(in>>r.x>>r.y>>r.z>>r.remaining>>r.school>>r.variant>>r.count)||!place(r.x,r.y,r.z)||!(r.remaining>0&&r.remaining<=36)||
           !r.school||r.school>=nextFish_||r.count<1||r.count>5)return false;
        if(version>=3&&!(in>>r.species))return false;
        if(r.species<0||r.species>=int(FishKinds.size())||!FishKinds[r.species].laysEggs||r.variant<0||r.variant>=FishKinds[r.species].skins)return false;
        fishRoe.push_back(r);
    }
    return true;
}
}

