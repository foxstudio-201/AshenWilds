#include "world/Weather.h"
#include "world/Atmosphere.h"
#include "world/PlayerMotion.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

namespace wilds {
namespace {
using State=GoblinState;
using Act=GoblinAct;
constexpr float tau=6.2831853f;
constexpr int noTarget=-2,travelerTarget=-1;
float square(float v){return v*v;}
float distance2(const Goblin& g,float x,float y,float z){return square(x-g.x)+square(y-g.y)+square(z-g.z);}
int cell(float v){return int(std::floor(v));}
void turnBody(Goblin& g,float angle,float speed,float dt){
    float turn=std::clamp(std::remainder(angle-g.yaw,tau),-speed*dt,speed*dt);
    g.yaw=std::remainder(g.yaw+turn,tau);
    g.headTurn=std::remainder(g.headTurn-turn*g.gazeWeight,tau);
}
struct BodyContact {float& x;float y;float& z;float radius,height;};
bool overlaps(BodyContact a,BodyContact b){
    return a.y+.001f<b.y+b.height&&b.y+.001f<a.y+a.height&&
           square(b.x-a.x)+square(b.z-a.z)<square(a.radius+b.radius);
}
void separate(const VoxelWorld& w,BodyContact a,BodyContact b,float share){
    if(!overlaps(a,b))return;
    float dx=b.x-a.x,dz=b.z-a.z,d=std::hypot(dx,dz);
    float depth=a.radius+b.radius-d+.0002f;
    dx=d>.00001f?dx/d:1.f;dz=d>.00001f?dz/d:0.f;
    auto push=[&](BodyContact body,float distance){
        auto fits=[&](float s){return PlayerMotion::ClearBody(w,body.x+dx*s,body.y,body.z+dz*s,body.radius,body.height);};
        if(!fits(distance)){
            float lo=0,hi=1;
            for(int i=0;i<7;++i){float m=(lo+hi)*.5f;if(fits(m*distance))lo=m;else hi=m;}
            distance*=lo;
        }
        body.x+=dx*distance;body.z+=dz*distance;return std::abs(distance);
    };
    float first=push(a,-depth*share);
    float second=share<1.f?push(b,depth-first):0.f;
    if(share>0.f&&share<1.f&&depth-first-second>.0002f)push(a,-(depth-first-second));
}
BodyContact body(Goblin& g){return {g.x,g.y,g.z,Goblin::Radius,Goblin::Height};}
uint32_t roll(Goblin& g){g.random=1664525u*g.random+1013904223u;return g.random>>8;}
bool positionValid(float x,float y,float z){
    return std::isfinite(x)&&atmosphere::validAltitude(y)&&std::isfinite(z)&&std::abs(x)<8388607&&std::abs(z)<8388607&&y>=Bottom;
}
void animate(Goblin& g,Act clip){
    if(g.clip==clip)return;
    g.previous=g.clip;g.previousPhase=g.phase;g.clip=clip;g.phase=0;g.blend=0;
}
void enter(Goblin& g,State state,float duration=0){g.state=state;g.timer=duration;}
bool evasive(State s){return s==State::Dodge||s==State::Backstep||s==State::Roll;}
bool sees(const VoxelWorld& w,const Goblin& g,float x,float y,float z){
    float yaw=g.yaw+g.headTurn*g.gazeWeight;
    return w.ClearDropPath({g.x+.11f*std::sin(yaw),g.y+Goblin::Eye,g.z+.11f*std::cos(yaw)},{x,y+.78f,z});
}
bool ground(const VoxelWorld& w,float x,float z,float from,float& height,bool allowWater){
    int ix=cell(x),iz=cell(z);
    if(!w.Explored(ix,iz))return false;
    for(int y=cell(from+1.02f);y>=std::max(w.FloorY(),cell(from)-3);--y){
        Block b=w.BodyMaterial(ix,y,iz);
        if(b==TerrainLava)return false;
        bool wet=w.Water(ix,y,iz)>0;
        if(wet&&!allowWater)return false;
        if(!IsSolid(b)&&!wet)continue;
        height=wet?y+.25f:y+BlockSurface(b,x-ix,z-iz);
        if(height>from+1.02f||height<from-2.1f)return false;
        for(float dy:{.09f,.84f,1.51f}){
            float v=height+dy;
            auto solid=w.BodyMaterial(ix,cell(v),iz);
            if(solid==TerrainLava||(IsSolid(solid)&&v-cell(v)>=BlockBottom(solid,x-ix,z-iz)&&v-cell(v)<BlockSurface(solid,x-ix,z-iz)))return false;
        }
        return true;
    }
    return false;
}
bool covered(const VoxelWorld& w,float x,float y,float z){
    Block material;
    return w.RainSurface(cell(x),cell(z),material)>y+1.65f;
}
void shelter(const VoxelWorld& w,Goblin& g){
    g.goalX=g.x;g.goalY=g.y;g.goalZ=g.z;
    if(covered(w,g.x,g.y,g.z))return;
    for(int radius:{2,4,7,10,13}){
        float offset=float(roll(g)%100)*.01f;
        for(int i=0;i<12;++i){
            float angle=tau*(i+offset)/12;
            float x=g.x+radius*std::cos(angle),z=g.z+radius*std::sin(angle),y;
            if(ground(w,x,z,g.y,y,false)&&covered(w,x,y,z)){
                g.goalX=x;g.goalY=y;g.goalZ=z;return;
            }
        }
    }
}
Act move(VoxelWorld& w,Goblin& g,float dx,float dz,float speed,float dt,bool turn=true){
    float length=std::hypot(dx,dz);
    if(length<.12f)return Act::Rest;
    float heading=std::atan2(dx,dz);
    float stride=std::min(length,dt*speed);
    for(float steer:{0.f,.55f,-.55f,1.1f,-1.1f,1.55f,-1.55f}){
        float angle=heading+steer*g.side,s=std::sin(angle),c=std::cos(angle);
        float x=g.x+stride*s,z=g.z+stride*c,y;
        float probe;
        if(!ground(w,x+Goblin::Radius*s,z+Goblin::Radius*c,g.y,probe,true)||!ground(w,x,z,g.y,y,true))continue;
        if(!PlayerMotion::ClearBody(w,x,y,z,Goblin::Radius,Goblin::Height)){
            if(probe<=y||!PlayerMotion::ClearBody(w,x,probe,z,Goblin::Radius,Goblin::Height))continue;
            y=probe;
        }
        if(turn){
            if(g.target!=noTarget&&g.state!=State::Flee){
                float facing=std::atan2(g.goalX-g.x,g.goalZ-g.z);
                angle=facing+std::clamp(std::remainder(angle-facing,tau),-1.05f,1.05f);
            }
            turnBody(g,angle,5.6f,dt);
        }
        g.x=x;g.z=z;
        if(y>g.y+.33f&&!evasive(g.state))g.vertical=.25f;
        g.y=y;
        if(w.Water(cell(x),cell(y),cell(z)))return Act::Swim;
        if(g.vertical>0)return Act::Jump;
        return speed>2.3f?Act::Run:Act::Walk;
    }
    return Act::Rest;
}
Goblin makeGoblin(uint32_t id,int64_t pack,uint32_t seed,float x,float y,float z,float yaw){
    Goblin g;
    g.id=id;g.pack=pack;g.random=seed;g.weapon=roll(g)%2?StoneAxe:WoodenClub;
    g.phase=(roll(g)%500)*.1f;g.yaw=yaw;g.x=g.goalX=x;g.y=g.goalY=y;g.z=g.goalZ=z;
    g.decision=1+float(id%3);g.sense=.045f*(id%7);g.side=(id%2)?-1.f:1.f;
    return g;
}
bool targetPosition(const VoxelWorld& w,int id,float& x,float& y,float& z){
    if(id==travelerTarget&&w.recipe.mode!=Mode::Creative&&w.player.health>0){
        x=w.player.x;y=w.player.y;z=w.player.z;return true;
    }
    auto it=w.animals.find(id);
    if(id<0||it==w.animals.end()||it->second.health<=0)return false;
    x=it->second.x;y=it->second.y;z=it->second.z;return true;
}
}

bool VoxelWorld::FirePitLit() const{
    auto p=FirePit();
    return Get(p.x,p.y,p.z)==Block::Flagstone&&Get(p.x,p.y+1,p.z)==Block::Air&&!Water(p.x,p.y+1,p.z);
}
void VoxelWorld::SetCampfireLit(Cell cell,bool lit){
    if(!Inside(cell.x,cell.y,cell.z))return;
    auto key=Key(cell.x,cell.y,cell.z);
    if(lit)litCampfires.insert(key);
    else litCampfires.erase(key);
}
int VoxelWorld::SpawnGoblinPack(int x,int z){
    if(!Explored(x,z)||goblins.size()>100000||nextGoblin_>1000000000)return 0;
    auto pack=Key(x,0,z);
    if(goblinSites_.contains(pack))return 0;
    auto seed=Hash(x,z,uint32_t(recipe.seed)^uint32_t(uint64_t(recipe.seed)>>32)^0xa4c5e38bu);
    int count=3+int(seed%5);
    std::vector<Goblin> group;
    for(int i=0;i<36&&int(group.size())<count;++i){
        float a=tau*(float(seed%97)/97+i*.381966f);
        float radius=2+i%5*.8f;
        float px=cell(x+radius*std::sin(a))+.5f,pz=cell(z+radius*std::cos(a))+.5f,py;
        if(!Explored(cell(px),cell(pz))||!ground(*this,px,pz,At(cell(px),cell(pz)).height+1.f,py,false))continue;
        if(std::any_of(group.begin(),group.end(),[&](auto& g){return std::hypot(px-g.x,pz-g.z)<1;}))continue;
        uint32_t id=nextGoblin_+uint32_t(group.size());
        group.push_back(makeGoblin(id,pack,Hash(i,int(id),seed),px,py,pz,a));
    }
    if(int(group.size())!=count)return 0;
    nextGoblin_+=count;goblinSites_.insert(pack);goblins.insert(goblins.end(),group.begin(),group.end());
    return count;
}
bool VoxelWorld::UseSpawnEgg(Block item,Cell space){
    if(IsDragonEgg(item))return UseDragonEgg(item,space);
    const auto* egg=EggFor(item);
    if(!egg||!Inside(space.x,space.y,space.z)||!Explored(space.x,space.z))return false;
    auto& held=player.belt[player.selected];
    if(held.type!=item||(recipe.mode!=Mode::Creative&&held.amount<=0))return false;
    if(egg->species!=MobSpecies::Goblin){
        if(!HatchFishItem(egg->species,space))return false;
        if(recipe.mode!=Mode::Creative&&--held.amount==0)held={};
        return true;
    }
    float x=space.x+.5f,z=space.z+.5f,y;
    if(!ground(*this,x,z,float(space.y),y,false)||y>space.y+.01f||y<space.y-1.01f)return false;
    if(!PlayerMotion::ClearBody(*this,x,y,z,Goblin::Radius,Goblin::Height)||
       (std::hypot(player.x-x,player.z-z)<Goblin::Radius+PlayerMotion::BodyRadius&&player.y<y+Goblin::Height&&player.y+player.Height()>y))return false;
    switch(egg->species){
        case MobSpecies::Goblin:{
            if(goblins.size()>=100000||nextGoblin_>=1000000000)return false;
            auto pack=Key(space.x,0,space.z);float nearest=100;
            for(const auto& g:goblins){
                float d=distance2(g,x,y,z);
                if(std::hypot(g.x-x,g.z-z)<2*Goblin::Radius&&std::abs(g.y-y)<Goblin::Height)return false;
                if(d<nearest){nearest=d;pack=g.pack;}
            }
            auto id=nextGoblin_;
            auto seed=Hash(space.x,space.z,uint32_t(recipe.seed)^id);
            goblins.push_back(makeGoblin(id,pack,seed,x,y,z,std::atan2(player.x-x,player.z-z)));
            ++nextGoblin_;goblinSites_.insert(pack);break;
        }
        default:return false;
    }
    if(recipe.mode!=Mode::Creative&&--held.amount==0)held={};
    return true;
}
void VoxelWorld::SeedGoblinPacks(){
    int near=0;
    for(const auto& g:goblins)if(std::abs(g.x-player.x)<80&&std::abs(g.z-player.z)<80)++near;
    if(near>=16)return;
    constexpr int sector=54;
    int sx=cell(player.x/sector),sz=cell(player.z/sector);
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        int gx=sx+dx,gz=sz+dz;auto h=Hash(gx,gz,uint32_t(recipe.seed)^0xdde783u);
        int x=gx*sector+6+int(h%42),z=gz*sector+6+int((h>>12)%42);
        float d=std::hypot(x-player.x,z-player.z);
        if(d<22||d>66||!Explored(x,z)||goblinSites_.contains(Key(x,0,z)))continue;
        auto habitat=At(x,z).habitat;
        if(habitat==Habitat::Ocean||habitat==Habitat::River||habitat==Habitat::Beach)continue;
        if(SpawnGoblinPack(x,z))return;
    }
}
void VoxelWorld::AlertGoblins(int64_t pack,int target,float x,float y,float z){
    for(auto& g:goblins)if(g.pack==pack&&g.health>0){
        bool fresh=g.target==noTarget;
        g.target=target;g.memory=5;g.goalX=x;g.goalY=y;g.goalZ=z;
        if(fresh&&g.state!=State::Flee){
            enter(g,State::Notice,35.f/24);animate(g,Act::Detect);
        }
    }
}
bool VoxelWorld::MeleeCritical(){
    ++combatRolls_;
    return Hash(int(combatRolls_&0x7fffffff),int(combatRolls_>>31),uint32_t(recipe.seed)^0x93ecb2u)%100<CriticalChance;
}
int VoxelWorld::DamageMob(int& health,Block weapon,float x,float y,float z,bool critical){
    int lost=std::min(std::max(health,0),MeleeDamage(weapon,critical));
    if(!lost)return 0;
    health-=lost;
    float drift=float(int(Hash(cell(x),cell(z),combatRolls_)%101)-50)*.008f;
    damageNumbers.push_back({x,y,z,0,drift,lost,critical});
    return lost;
}
bool VoxelWorld::StrikeGoblin(uint32_t id,Block tool){
    auto it=std::find_if(goblins.begin(),goblins.end(),[&](auto& g){return g.id==id;});
    if(it==goblins.end()||distance2(*it,player.x,player.y,player.z)>16||!sees(*this,*it,player.x,player.y,player.z))return false;
    auto& g=*it;
    if(recipe.mode!=Mode::Creative)AlertGoblins(g.pack,travelerTarget,player.x,player.y,player.z);
    float dx=player.x-g.x,dz=player.z-g.z;
    bool front=dx*std::sin(g.yaw)+dz*std::cos(g.yaw)>0;
    if(evasive(g.state)||(g.state==State::Parry&&front))return true;
    if(front&&g.state!=State::Flee&&g.state!=State::Notice&&g.defense<=0&&roll(g)%100<44){
        auto choice=roll(g)%4;g.side=roll(g)%2?1.f:-1.f;g.defense=2.1f;
        if(choice==0&&g.weapon!=Block::Air){enter(g,State::Parry,.52f);animate(g,Act::BlockWeapon);}
        else{enter(g,choice==1?State::Backstep:choice==2?State::Roll:State::Dodge,.48f);animate(g,Act::Hop);}
        return true;
    }
    DamageMob(g.health,tool,g.x,g.y+1.22f,g.z,MeleeCritical());
    FinishGoblinHit(it,player.x,player.y,player.z);
    return true;
}
void VoxelWorld::FinishGoblinHit(std::vector<Goblin>::iterator it,float attackerX,float attackerY,float attackerZ){
    auto& g=*it;float dx=attackerX-g.x,dz=attackerZ-g.z;
    Cell feet{cell(g.x),cell(g.y),cell(g.z)};
    if(!g.health){
        float d=std::hypot(dx,dz);
        goblinCorpses.push_back({g,d>.001f?-dx/d:std::sin(g.yaw),d>.001f?-dz/d:std::cos(g.yaw)});
        if(g.weapon!=Block::Air&&roll(g)%100<40)Drop(feet,g.weapon);
        else experienceOrbs.push_back({g.x,g.y+.18f,g.z,1.8f,0,3+int(roll(g)%6)});
        goblins.erase(it);
    }else if(g.health<=Goblin::MaxHealth/4&&g.state!=State::Flee){
        if(g.weapon!=Block::Air){Drop(feet,g.weapon);g.weapon=Block::Air;}
        g.goalX=attackerX;g.goalY=attackerY;g.goalZ=attackerZ;
        enter(g,State::Flee);animate(g,Act::Run);
    }
}

bool VoxelWorld::TouchesGoblin(float x,float y,float z,float radius,float height) const{
    for(const auto& g:goblins)if(y+.001f<g.y+Goblin::Height&&g.y+.001f<y+height&&
        square(g.x-x)+square(g.z-z)<square(radius+Goblin::Radius))return true;
    return false;
}
void VoxelWorld::ResolvePlayerContacts(){
    if(player.health<=0)return;
    BodyContact traveler{player.x,player.y,player.z,PlayerMotion::BodyRadius,player.Height()};
    for(auto& g:goblins)separate(*this,traveler,body(g),player.forging?0.f:.44f);
}

void VoxelWorld::ChoosePackAttackers(float dt){
    std::map<KeyType,std::vector<const Goblin*>> engaged;
    for(const auto& g:goblins){
        if(g.target==noTarget||g.state==State::Flee||std::abs(g.x-player.x)>85||std::abs(g.z-player.z)>85)continue;
        engaged[g.pack].push_back(&g);
    }
    std::erase_if(packTurns_,[&](const auto& entry){return !engaged.contains(entry.first);});
    for(const auto& [pack,members]:engaged){
        auto& turn=packTurns_[pack];turn.remaining-=dt;turn.pause-=dt;
        const Goblin* next=nullptr;bool keep=false;
        for(const Goblin* g:members){
            if(g->id==turn.active&&(g->state==State::Strike||(turn.remaining>0&&g->state==State::Hunt)))keep=true;
            if(g->state!=State::Hunt||g->recover>dt)continue;
            if(!next){next=g;continue;}
            if(!turn.last){
                if(distance2(*g,g->goalX,g->goalY,g->goalZ)<distance2(*next,next->goalX,next->goalY,next->goalZ))next=g;
            }else if(uint32_t(g->id-turn.last-1)<uint32_t(next->id-turn.last-1))next=g;
        }
        if(keep)continue;
        turn.active=0;
        if(next&&turn.pause<=0){
            turn.active=turn.last=next->id;
            turn.remaining=2.4f+std::hypot(next->x-next->goalX,next->z-next->goalZ)/2.5f;
        }
    }
}
void VoxelWorld::StepGoblins(float delta,const GoblinEyes& eyes){
    float dt=std::clamp(delta,0.f,.1f);
    if(!dt||!Ready())return;
    for(auto& corpse:goblinCorpses)corpse.age+=dt;
    std::erase_if(goblinCorpses,[](const auto& c){return c.age>=GoblinCorpse::RestTime+GoblinCorpse::SinkTime;});
    for(auto& number:damageNumbers)number.age+=dt;
    std::erase_if(damageNumbers,[](const auto& number){return number.age>=DamageNumberLifetime;});
    ChoosePackAttackers(dt);
    if((goblinSpawnClock_-=dt)<=0){SeedGoblinPacks();goblinSpawnClock_=3;}
    const Cell hearth=FirePit();
    const bool hearthLit=FirePitLit();
    for(auto& g:goblins){
        if(std::abs(g.x-player.x)>85||std::abs(g.z-player.z)>85)continue;
        g.age+=dt;g.timer-=dt;g.memory-=dt;g.sense-=dt;g.defense-=dt;g.recover-=dt;g.decision-=dt;g.vertical-=dt;
        g.phase+=dt;g.previousPhase+=dt;g.blend=std::min(1.f,g.blend+dt*5.5f);
        float feet;
        if(!ground(*this,g.x,g.z,g.y,feet,true)||feet<g.y-.025f){
            g.fallSpeed=std::max(g.fallSpeed-14.f*dt,-12.f);
            float next=std::max(float(FloorY()+1),g.y+g.fallSpeed*dt);
            int x=cell(g.x),z=cell(g.z),y=cell(next);
            auto support=BodyMaterial(x,y,z);
            if(IsSolid(support))next=std::max(next,y+BlockSurface(support,g.x-x,g.z-z));
            g.y=std::min(g.y,next);
        }else g.fallSpeed=0;
        float tx=0,ty=0,tz=0;
        if(g.sense<=0){
            g.sense=.29f+.013f*(g.id%5);
            int found=noTarget;float closest=401;
            float heading=g.yaw+g.headTurn*g.gazeWeight;
            MobView view{{g.x,g.y+Goblin::Eye,g.z},{std::sin(heading)*std::cos(g.headPitch),std::sin(g.headPitch),std::cos(heading)*std::cos(g.headPitch)}};
            if(eyes)if(auto rig=eyes(g))view=*rig;
            auto detect=[&](int id,float range){
                float x,y,z;if(!targetPosition(*this,id,x,y,z))return;
                float d=distance2(g,x,y,z);
                float eyeY=y+(id==travelerTarget?player.Eye():.78f);
                if(id!=g.target&&!view.InView(x,eyeY,z))return;
                if(d<=range*range&&d<closest&&ClearDropPath(view.eye,{x,eyeY,z})){found=id;closest=d;tx=x;ty=y;tz=z;}
            };
            detect(travelerTarget,15);
            for(const auto& [id,animal]:animals)if(id>=0)detect(id,20);
            if(found!=noTarget)AlertGoblins(g.pack,found,tx,ty,tz);
        }
        bool target=targetPosition(*this,g.target,tx,ty,tz);
        if((!target||g.memory<=0)&&g.state!=State::Flee){
            g.target=noTarget;
            if(g.state==State::Hunt||g.state==State::Strike||g.state==State::Notice){enter(g,State::Roam);g.decision=0;}
        }
        auto chase=[&](float x,float z,float speed){animate(g,move(*this,g,x-g.x,z-g.z,speed,dt));};
        if(g.state==State::Flee){
            float dx=g.x-g.goalX,dz=g.z-g.goalZ;
            if(std::hypot(dx,dz)<22)animate(g,move(*this,g,dx,dz,3.9f,dt));
            else animate(g,Act::Look);
            continue;
        }
        if(evasive(g.state)||g.state==State::Parry){
            if(evasive(g.state)){
                float a=g.yaw+(g.state==State::Backstep?tau*.5f:g.side*tau*.25f);
                move(*this,g,std::sin(a)*2,std::cos(a)*2,3.6f,dt,false);
            }
            if(g.timer<=0){enter(g,g.target==noTarget?State::Roam:State::Hunt);g.recover=.32f;}
            continue;
        }
        if(g.target!=noTarget){
            float dx=g.goalX-g.x,dz=g.goalZ-g.z;
            float dist=std::hypot(dx,dz);
            if(g.state==State::Notice){turnBody(g,std::atan2(dx,dz),2.6f,dt);if(g.timer<=0)enter(g,State::Hunt);continue;}
            auto& turn=packTurns_[g.pack];
            if(turn.active!=g.id){
                if(g.state==State::Strike)enter(g,State::Hunt);
                float bearing=std::atan2(-dx,-dz);
                float sector=2.399963f*g.id;
                float angle=bearing+std::clamp(std::remainder(sector-bearing,tau),-.48f,.48f);
                float radius=3.25f+.23f*(g.id%4);
                float stepX=dx+std::sin(angle)*radius,stepZ=dz+std::cos(angle)*radius;
                if(std::hypot(stepX,stepZ)>.28f)animate(g,move(*this,g,stepX,stepZ,dist>6?2.7f:1.65f,dt));
                else {turnBody(g,std::atan2(dx,dz),4.f,dt);animate(g,Act::Guard);}
                continue;
            }
            if(g.state==State::Strike){
                constexpr float contact=15.f/24, duration=26.f/24;
                if(g.timer<=duration-contact&&g.timer+dt>duration-contact&&target&&distance2(g,tx,ty,tz)<square(2.15f)&&sees(*this,g,tx,ty,tz)){
                    bool critical=MeleeCritical();
                    if(g.target==travelerTarget){int before=player.health;player.Hit(MeleeDamage(g.weapon,critical),Traveler::Cause::Goblin);
                        if(player.health<before)DefendOwner(DragonFocus::Goblin,g.id);}
                    else DamageMob(animals.at(g.target).health,g.weapon,tx,ty+1.05f,tz,critical);
                }
                if(g.timer<=0){enter(g,State::Hunt);g.recover=.42f+.16f*(g.id%3);turn.active=0;turn.pause=.24f;}
            }else if(dist<=1.65f&&target&&std::abs(ty-g.y)<1.4f&&sees(*this,g,tx,ty,tz)){
                turnBody(g,std::atan2(dx,dz),6.f,dt);
                if(g.recover<=0){enter(g,State::Strike,26.f/24);animate(g,Act::Attack);g.phase=0;}
                else animate(g,Act::Guard);
            }else{
                float repelX=0,repelZ=0;
                for(const auto& mate:goblins)if(mate.pack==g.pack&&mate.id!=g.id){
                    float x=g.x-mate.x,z=g.z-mate.z,d=x*x+z*z;
                    if(d>.0001f&&d<.8f){repelX+=x/d;repelZ+=z/d;}
                }
                chase(g.goalX+repelX,g.goalZ+repelZ,3.15f);
            }
            continue;
        }
        if(g.decision<=0){
            auto weather=WeatherAt(g.x,g.z);
            g.decision=2.5f+float(roll(g)%25)*.1f;
            Cell pit=hearth;
            float fireDistance=hearthLit?distance2(g,pit.x+.5f,pit.y+1.f,pit.z+.5f):1e20f;
            for(auto key:litCampfires){
                auto site=Decode(key);
                float d=distance2(g,site.x+.5f,site.y+1.f,site.z+.5f);
                if(d<fireDistance){pit=site;fireDistance=d;}
            }
            if(weather.precipitation>.36f||weather.storm>.40f||weather.vortex>.25f){
                enter(g,State::Shelter);shelter(*this,g);
            }else if(fireDistance<square(12)){
                enter(g,State::Revel);
                float a=g.id*2.399963f;
                g.goalX=pit.x+.5f+2.4f*std::sin(a);g.goalZ=pit.z+.5f+2.4f*std::cos(a);
            }else{
                enter(g,State::Roam);Cell home=Decode(g.pack);
                if(roll(g)%3==0){
                    g.goalX=home.x+.5f+int(roll(g)%15)-7;g.goalZ=home.z+.5f+int(roll(g)%15)-7;
                }else{g.goalX=g.x;g.goalZ=g.z;}
            }
        }
        if(std::hypot(g.goalX-g.x,g.goalZ-g.z)>.25f)chase(g.goalX,g.goalZ,g.state==State::Shelter?2.6f:1.25f);
        else if(g.state==State::Revel){float a=g.id*2.399963f;g.yaw=a+tau*.5f;animate(g,Act::Dance);g.phase=float(std::fmod(dayTime,4.));}
        else if(g.state==State::Shelter)animate(g,Act::Idle);
        else if(g.clip!=Act::Idle&&g.clip!=Act::Look&&g.clip!=Act::Fidget&&g.clip!=Act::Scratch){
            const Act idle[]={Act::Idle,Act::Idle,Act::Look,Act::Scratch,Act::Fidget};
            animate(g,idle[roll(g)%5]);
        }
    }
    std::vector<Goblin*> nearby;
    for(auto& g:goblins){
        if(std::abs(g.x-player.x)>85||std::abs(g.z-player.z)>85)continue;
        nearby.push_back(&g);
        float x=0,y=0,z=0;
        bool lock=g.state!=State::Flee&&targetPosition(*this,g.target,x,y,z);
        float yaw=0,pitch=0;
        if(lock){
            yaw=std::clamp(std::remainder(std::atan2(x-g.x,z-g.z)-g.yaw,tau),-1.34f,1.34f);
            float targetHeight=g.target==travelerTarget?player.Eye():.85f;
            pitch=std::clamp(std::atan2(y+targetHeight-g.y-Goblin::Eye,std::max(.01f,std::hypot(x-g.x,z-g.z))),-.76f,.76f);
        }
        bool scanning=!lock&&g.state==State::Roam;
        if(scanning){
            float phase=g.age*.81f+float(g.id%31);
            yaw=.56f*std::sin(phase)*std::cos(phase*.31f);
            pitch=.09f*std::sin(phase*.72f);
        }
        g.headTurn+=std::clamp(std::remainder(yaw-g.headTurn,tau),-12.f*dt,12.f*dt);
        g.headPitch=std::lerp(g.headPitch,pitch,1-std::exp(-16.f*dt));
        g.gazeWeight=std::lerp(g.gazeWeight,lock?1.f:scanning?.72f:0.f,1-std::exp(-15.f*dt));
    }
    for(int pass=0;pass<3&&!nearby.empty();++pass){
        std::sort(nearby.begin(),nearby.end(),[](auto a,auto b){return a->x<b->x;});
        for(size_t i=0;i<nearby.size();++i)for(size_t j=i+1;j<nearby.size();++j){
            if(nearby[j]->x-nearby[i]->x>2*Goblin::Radius+.1f)break;
            separate(*this,body(*nearby[i]),body(*nearby[j]),.5f);
        }
        ResolvePlayerContacts();
    }
}

void VoxelWorld::ResolveDragonContacts(){
    std::vector<Dragon*> near;
    for(auto& d:dragons)if(std::abs(d.x-player.x)<96&&std::abs(d.z-player.z)<96)near.push_back(&d);
    std::sort(near.begin(),near.end(),[](auto a,auto b){return a->x<b->x;});
    for(size_t i=0;i<near.size();++i){
        auto& d=*near[i];BodyContact hull{d.x,d.y,d.z,d.BodyRadius(),d.BodyHeight()};
        if(d.id!=mountedDragon&&!mountedDragon)separate(*this,hull,{player.x,player.y,player.z,PlayerMotion::BodyRadius,player.Height()},player.forging?1.f:.10f);
        for(auto& g:goblins)if(g.health>0)separate(*this,hull,body(g),.15f);
        for(auto& [id,a]:animals)if(a.health>0)separate(*this,hull,{a.x,a.y,a.z,.4f,1.1f},.18f);
        for(size_t j=i+1;j<near.size();++j){
            auto& b=*near[j];if(b.x-d.x>3.2f)break;
            separate(*this,hull,{b.x,b.y,b.z,b.BodyRadius(),b.BodyHeight()},.5f);
        }
    }
    if(auto d=Mount()){player.x=d->x;player.y=d->y+.9f*d->Size();player.z=d->z;}
}
void VoxelWorld::StepExperience(float delta){
    float dt=std::clamp(delta,0.f,.1f);
    if(!dt)return;
    std::erase_if(experienceOrbs,[&](ExperienceOrb& orb){
        orb.age+=dt;
        if(orb.age>=DropLifetime)return true;
        float dx=player.x-orb.x,dz=player.z-orb.z,dy=player.y+player.Height()*.48f-orb.y;
        float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        if(player.health>0&&square(dx)+square(dz)+square(orb.y-player.y)<=25&&
           ClearDropPath({orb.x,orb.y,orb.z},{player.x,player.y+player.Height()*.48f,player.z})){
            float step=std::min(distance,(3.3f+std::max(0.f,5-distance)*2)*dt);
            if(distance<=step+.16f){player.GainExperience(orb.value);return true;}
            orb.x+=dx*step/distance;orb.y+=dy*step/distance;orb.z+=dz*step/distance;orb.vy=0;
        }else{
            orb.vy=std::max(-8.f,orb.vy-9*atmosphere::gravityFraction(orb.y)*dt);
            float next=orb.y+orb.vy*dt;
            int x=cell(orb.x),z=cell(orb.z),y=cell(next-.09f);
            float top=y+BlockSurface(Get(x,y,z),orb.x-x,orb.z-z);
            if(IsSolid(Get(x,y,z))&&next<top+.09f&&orb.vy<=0){next=top+.09f;orb.vy=0;}
            orb.y=std::max(float(FloorY())+.1f,next);
        }
        return false;
    });
}

void VoxelWorld::SaveGoblins(std::ostream& out) const{
    if(combatRolls_)out<<"combatRolls "<<combatRolls_<<'\n';
    if(!litCampfires.empty()){
        out<<"campfires "<<litCampfires.size()<<'\n';
        for(auto key:litCampfires)out<<key<<'\n';
    }
    if(goblinSites_.empty()&&experienceOrbs.empty())return;
    out<<"goblinPacks "<<nextGoblin_<<' '<<goblinSites_.size()<<' '<<goblins.size()<<' '<<experienceOrbs.size()<<'\n';
    for(auto key:goblinSites_)out<<key<<'\n';
    for(auto& g:goblins)out<<g.id<<' '<<g.pack<<' '<<g.random<<' '<<g.x<<' '<<g.y<<' '<<g.z<<' '<<g.yaw<<' '<<g.health<<' '<<int(g.weapon)<<' '<<g.goalX<<' '<<g.goalY<<' '<<g.goalZ<<'\n';
    for(auto& e:experienceOrbs)out<<e.x<<' '<<e.y<<' '<<e.z<<' '<<e.vy<<' '<<e.age<<' '<<e.value<<'\n';
}
bool VoxelWorld::ReadGoblins(std::istream& in){
    size_t sites,live,orbs;
    if(!(in>>nextGoblin_>>sites>>live>>orbs)||!nextGoblin_||nextGoblin_>1000000010||sites>4000000||live>100007||orbs>100000)return false;
    for(size_t i=0;i<sites;++i){KeyType key;if(!(in>>key)||key<0||!goblinSites_.insert(key).second)return false;}
    std::set<uint32_t> seen;
    for(size_t i=0;i<live;++i){
        Goblin g;int weapon;
        if(!(in>>g.id>>g.pack>>g.random>>g.x>>g.y>>g.z>>g.yaw>>g.health>>weapon>>g.goalX>>g.goalY>>g.goalZ)||
           !g.id||g.id>=nextGoblin_||!seen.insert(g.id).second||!goblinSites_.contains(g.pack)||!positionValid(g.x,g.y,g.z)||
           !positionValid(g.goalX,g.goalY,g.goalZ)||!std::isfinite(g.yaw)||g.health<1||g.health>Goblin::MaxHealth||
           !(weapon==int(StoneAxe)||weapon==int(WoodenClub)||(weapon==0&&g.health<=Goblin::MaxHealth/4)))return false;
        g.weapon=Block(weapon);g.side=g.id%2?-1.f:1.f;
        if(g.weapon==Block::Air)g.state=State::Flee;
        goblins.push_back(g);
    }
    for(size_t i=0;i<orbs;++i){
        ExperienceOrb e;
        if(!(in>>e.x>>e.y>>e.z>>e.vy>>e.age>>e.value)||!positionValid(e.x,e.y,e.z)||!(std::abs(e.vy)<=16)||!(e.age>=0&&e.age<DropLifetime)||e.value<1||e.value>10000)return false;
        experienceOrbs.push_back(e);
    }
    return true;
}
}
