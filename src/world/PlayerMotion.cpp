#include "world/PlayerMotion.h"
#include "world/Atmosphere.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
constexpr float Radius=PlayerMotion::BodyRadius, Epsilon=.0001f;
int cell(float v){return int(std::floor(v));}
bool intersects(int64_t seed,Block type,Cell c,float x,float y,float z,float height,float radius=Radius,float* ledge=nullptr){
    if(!IsSolid(type))return false;
    x-=c.x;y-=c.y;z-=c.z;
    auto hits=[&](CollisionBox box){
        if(box.y1<=box.y0||x+radius<=box.x0+Epsilon||x-radius>=box.x1-Epsilon||
           z+radius<=box.z0+Epsilon||z-radius>=box.z1-Epsilon||
           y+height<=box.y0+Epsilon||y>=box.y1-Epsilon)return false;
        if(ledge)*ledge=std::max(*ledge,c.y+box.y1);
        return true;
    };
    bool contact=false;
    if(ModelCollider(type)){
        for(auto box:ModelBoxes(type,type==StoneFragments?FragmentForm(seed,c):-1))if(hits(box)){
            if(!ledge)return true;
            contact=true;
        }
        return contact;
    }
    if(!IsStair(type)&&!IsSlab(type))return hits({0,0,0,1,SolidHeight(type),1});
    for(int dz=0;dz<2;++dz)for(int dx=0;dx<2;++dx){
        float u=dx*.5f+.25f,v=dz*.5f+.25f;
        if(hits({u-.25f,BlockBottom(type,u,v),v-.25f,u+.25f,BlockSurface(type,u,v),v+.25f})){
            if(!ledge)return true;
            contact=true;
        }
    }
    return contact;
}
bool solid(const VoxelWorld& w,float x,float y,float z,float height,float radius=Radius,float* ledge=nullptr){
    if(!VoxelWorld::Inside(cell(x),Bottom,cell(z))||!atmosphere::validAltitude(y)||y<w.FloorY()+1)return true;
    if(y>=w.TopY()+2.f)return false;
    bool contact=false;
    // Inclined branches extend into the layer above or below their owning cell.
    // Cactus arms also reach a quarter block into the adjacent column.
    for(int i=cell(x-radius-.25f+Epsilon);i<=cell(x+radius+.25f-Epsilon);++i)
        for(int j=cell(z-radius-.25f+Epsilon);j<=cell(z+radius+.25f-Epsilon);++j)
            for(int k=cell(y-.6875f+Epsilon);k<=cell(y+height+1.0625f-Epsilon);++k){
                auto type=w.BodyMaterial(i,k,j);
                if(intersects(w.recipe.seed,type,{i,k,j},x,y,z,height,radius,ledge)){
                    if(!ledge)return true;
                    contact=true;
                }
            }
    return contact;
}
float approach(float from,float to,float amount){return from+std::clamp(to-from,-amount,amount);}
}
bool PlayerMotion::Overlaps(const Traveler& p,Cell b,Block type,int64_t seed){
    return intersects(seed,type,b,p.x,p.y,p.z,p.Height());
}
bool PlayerMotion::ClearBody(const VoxelWorld& w,float x,float y,float z,float radius,float height){
    return !solid(w,x,y,z,height,radius);
}
bool PlayerMotion::Underwater(const VoxelWorld& w,float x,float y,float z){
    int k=cell(y);float h=w.WaterHeight(cell(x),k,cell(z));return h>0 && y<k+h;
}
bool PlayerMotion::InLava(const VoxelWorld& w,float x,float y,float z){
    int k=cell(y);float h=w.LavaHeight({cell(x),k,cell(z)});return h>0 && y<k+h;
}
void PlayerMotion::Update(VoxelWorld& w,const MoveInput& requested,float seconds){
    const MoveInput in=w.player.forging?MoveInput{}:requested;
    if(w.player.forging){pendingJump_=sprintLatch_=false;jumpTimer_=forwardTimer_=0;}
    if(atmosphere::spaceFraction(w.player.y)>0){
        const auto& v=w.player.driftVelocity;
        vx_=v[0];vy_=v[1];vz_=v[2];
    }
    // Event edges are consumed once even when a frame spans several simulation ticks.
    w.StepTemperature(std::clamp(seconds,0.f,.25f));
    if(in.jumpPressed && w.recipe.mode==Mode::Creative){
        if(jumpTimer_>0){w.player.flying=!w.player.flying;vy_*=atmosphere::spaceFraction(w.player.y);jumpTimer_=0;}else jumpTimer_=.32f;
    }
    if(in.forwardPressed){
        if(forwardTimer_>0)sprintLatch_=true;
        forwardTimer_=.30f;
    }
    pendingJump_|=in.jumpPressed;
    accumulator_+=std::clamp(seconds,0.f,.25f);
    constexpr float dt=1.f/120;
    while(accumulator_>=dt && w.player.health>0){
        MoveInput tick=in;tick.jump|=pendingJump_;pendingJump_=false;
        Step(w,tick,dt);accumulator_-=dt;
    }
    w.player.driftVelocity={vx_,vy_,vz_};
}
void PlayerMotion::Step(VoxelWorld& w,const MoveInput& in,float dt){
    auto& p=w.player;
    jumpTimer_=std::max(0.f,jumpTimer_-dt);forwardTimer_=std::max(0.f,forwardTimer_-dt);
    if(in.forward<.2f||in.sneak)sprintLatch_=false;
    if(in.sprint&&in.forward>.2f&&!in.sneak)sprintLatch_=true;
    bool wet=Underwater(w,p.x,p.y+.09f,p.z),headWet=Underwater(w,p.x,p.y+p.Eye(),p.z);
    bool lava=InLava(w,p.x,p.y+.09f,p.z),inFluid=wet||lava;
    bool headInFluid=headWet||InLava(w,p.x,p.y+p.Eye(),p.z);
    const bool costs=w.recipe.mode!=Mode::Creative;
    if(costs&&(p.stamina<1.f||p.hunger<=0))sprintLatch_=false;
    bool swim=inFluid&&!p.flying&&sprintLatch_&&in.forward>.2f&&(headInFluid||p.stance==Stance::Swimming);
    const float space=atmosphere::spaceFraction(p.y);
    Stance wanted=swim?Stance::Swimming:in.sneak&&!inFluid&&!p.flying&&space==0?Stance::Crouching:Stance::Standing;
    float oldHeight=p.Height();auto old=p.stance;p.stance=wanted;
    if(p.Height()>oldHeight&&solid(w,p.x,p.y,p.z,p.Height())){
        p.stance=Stance::Crouching;
        if(solid(w,p.x,p.y,p.z,p.Height()))p.stance=old;
    }
    const bool sneak=p.stance==Stance::Crouching&&!inFluid&&!p.flying;
    float velocity=p.flying?(sprintLatch_?19.f:10.9f):lava?(swim?2.1f:.94f):wet?(swim?5.6f:2.15f):sneak?1.295f:sprintLatch_?5.612f:4.317f;
    float thermal=costs?p.ThermalStress():0.f;
    velocity*=1.f-.38f*thermal;
    float length=std::max(1.f,std::hypot(in.forward,in.side)),f=in.forward/length,s=in.side/length;
    if(swim)f*=std::cos(p.pitch);
    float dx=(std::sin(p.yaw)*f+std::cos(p.yaw)*s)*velocity;
    float dz=(-std::cos(p.yaw)*f+std::sin(p.yaw)*s)*velocity;
    const auto flow=wet?w.Current(cell(p.x),cell(p.y+.09f),cell(p.z)):std::array<float,3>{};
    dx+=std::clamp(flow[0],-4.f,4.f);dz+=std::clamp(flow[2],-4.f,4.f);
    float accel=p.flying?45.f:lava?8.f:wet?12.f:grounded_?43.f:10.f;
    const auto initial=std::array{vx_,vy_,vz_};
    vx_=approach(vx_,dx,accel*dt);vz_=approach(vz_,dz,accel*dt);
    if(p.flying)vy_=approach(vy_,velocity*(int(in.jump)-int(in.sneak)),65*dt);
    else if(inFluid){
        float target=-.68f+(swim?std::sin(p.pitch)*5.4f:0.f);
        if(in.jump)target=3.5f;else if(in.sneak)target=-3.4f;
        if(lava)target*=.42f;
        target+=std::clamp(flow[1],-3.f,1.f);
        vy_=approach(vy_,target,(lava?14.f:in.jump?21.f:9.f)*dt);
        if(lava)vy_=std::max(vy_,-3.2f);
        fallPeak_=p.y;
    }else{
        if(grounded_&&in.jump){if(costs)p.stamina=std::max(0.f,p.stamina-3.f);vy_=8.8f;grounded_=false;if(sprintLatch_){vx_+=std::sin(p.yaw)*2.3f;vz_-=std::cos(p.yaw)*2.3f;}}
        vy_=std::max(-72.f,vy_-30.4f*dt);
    }
    if(space>0){
        const float ahead=f*std::cos(p.pitch);
        const float thrust=p.flying?3.f:1.1f;
        const float limit=p.flying?velocity:8.f;
        vx_=std::lerp(vx_,atmosphere::drift(initial[0],std::sin(p.yaw)*ahead+std::cos(p.yaw)*s,limit,thrust,dt),space);
        vz_=std::lerp(vz_,atmosphere::drift(initial[2],-std::cos(p.yaw)*ahead+std::sin(p.yaw)*s,limit,thrust,dt),space);
        const float up=std::clamp(f*std::sin(p.pitch)+int(in.jump)-int(in.sneak),-1.f,1.f);
        // Air movement already includes weight (or powered hover). Restore the
        // remaining planetary pull as lift and atmospheric controls fall away.
        float residualGravity=atmosphere::gravityFraction(p.y)-(1.f-space);
        if(p.flying&&up==0.f){
            const float damping=std::exp(-5.f*dt);
            vy_=std::lerp(initial[1]*damping,initial[1],space);
        }else vy_=std::lerp(vy_,atmosphere::drift(initial[1],up,limit,thrust,dt),space);
        // A powered climb supports the flyer against the pull left after blending air and drift controls.
        const float lift=p.flying?std::max(0.f,up):0.f;
        vy_-=30.4f*residualGravity*(1.f-lift)*dt;
        if(residualGravity>0&&initial[1]>=-72.f)vy_=std::max(vy_,-72.f);
    }
    vortexCooldown_=std::max(0.f,vortexCooldown_-dt);
    const auto& core=w.vortex;
    float rx=p.x-core.x,rz=p.z-core.z,range=std::max(.45f,std::hypot(rx,rz));
    float reach=7.f+core.radius*1.7f;
    bool caught=false;
    if(core.power>.38f&&vortexCooldown_<=0&&range<reach&&p.y<core.y+39){
        Block roof;float cover=w.RainSurface(cell(p.x),cell(p.z),roof);
        caught=p.y+p.Height()+.2f>=cover||(core.water&&roof==Block::Water&&p.y+p.Height()>cover-1.f);
    }
    if(caught){
        float pull=core.power*(1.f-.65f*range/reach),blend=1-std::exp(-3.8f*pull*dt);
        float swirl=5.f+core.grade*2.f;
        vx_=std::lerp(vx_,(-rx*1.75f-rz/range*swirl),blend);
        vz_=std::lerp(vz_,(-rz*1.75f+rx/range*swirl),blend);
        vy_=std::lerp(vy_,10.f+core.grade*2.8f,1-std::exp(-7.f*pull*dt));
        vortexTime_+=dt;
        if(vortexTime_>1.7f+core.grade*.23f){
            float launch=15.f+core.grade*3.0f;
            vx_=rx/range*launch-rz/range*4;vz_=rz/range*launch+rx/range*4;
            vy_=9.f+core.grade;vortexCooldown_=3.3f;vortexTime_=0;
        }
    }else vortexTime_=0;
    if(p.forging){
        vx_=vy_=vz_=0;
        fallPeak_=p.y;
    }
    auto canMove=[&](float x,float z){
        if(solid(w,x,p.y,z,p.Height()))return false;
        return !sneak||!grounded_||in.jump||solid(w,x,p.y-.60f,z,p.Height());
    };
    const float nx=p.x+vx_*dt,nz=p.z+vz_*dt;
    bool wall=solid(w,nx,p.y,p.z,p.Height())||solid(w,p.x,p.y,nz,p.Height());
    if(inFluid&&!p.flying&&wall&&in.forward>.1f){
        // A bank may rise one whole block above the water line. A clear lip gives
        // the swimmer an upward impulse; the ordinary swept collision still applies.
        float bx=p.x+std::sin(p.yaw)*(Radius+.14f),bz=p.z-std::cos(p.yaw)*(Radius+.14f);
        int waterY=cell(p.y+.09f);
        auto fluidHeight=[&](int y){return lava?w.LavaHeight({cell(p.x),y,cell(p.z)}):w.WaterHeight(cell(p.x),y,cell(p.z));};
        while(waterY<Ceiling&&fluidHeight(waterY+1)>0)++waterY;
        float surface=waterY+fluidHeight(waterY);
        int bank=cell(surface+1.13f);
        while(bank>cell(p.y)&&!IsSolid(w.BodyMaterial(cell(bx),bank-1,cell(bz))))--bank;
        if(p.y+p.Height()>surface-.18f && bank>p.y && bank-surface<=1.13f && !solid(w,bx,float(bank)+.005f,bz,p.Height())){
            if(in.jump || p.y+p.Eye()>=surface-.18f)vy_=std::max(vy_,std::sqrt(2.f*30.4f*(bank+.19f-p.y)));
        }
    }
    if(grounded_&&!p.flying&&!inFluid&&wall&&(std::abs(vx_)+std::abs(vz_)>.01f)){
        float ledge=p.y;
        solid(w,nx,p.y,nz,p.Height(),Radius,&ledge);
        if(ledge>p.y&&ledge-p.y<=.51f&&!solid(w,p.x,p.y,p.z,p.Height()+ledge-p.y)&&
           !solid(w,nx,ledge,nz,p.Height()))p.y=ledge;
    }
    if(canMove(nx,p.z))p.x=nx;else vx_=0;
    if(canMove(p.x,nz))p.z=nz;else vz_=0;
    w.ResolvePlayerContacts();
    float delta=vy_*dt;grounded_=false;
    auto blockedY=[&](float y){return solid(w,p.x,y,p.z,p.Height())||w.TouchesGoblin(p.x,y,p.z,Radius,p.Height());};
    if(!blockedY(p.y+delta))p.y+=delta;
    else if(delta!=0){
        float lo=0,hi=1;for(int i=0;i<11;++i){float mid=(lo+hi)*.5f;if(blockedY(p.y+delta*mid))hi=mid;else lo=mid;}
        p.y+=lo*delta;grounded_=delta<0;
        if(grounded_){
            if(!inFluid&&!p.flying&&w.recipe.mode==Mode::Survival)p.Hit(std::max(0,int(std::ceil(fallPeak_-p.y-3.05f)))*5,Traveler::Cause::Fall);
            fallPeak_=p.y;if(p.flying&&in.sneak)p.flying=false;
        }
        vy_=0;
    }else if(p.flying||p.forging)grounded_=solid(w,p.x,p.y-.003f,p.z,p.Height());
    if(inFluid||p.flying)fallPeak_=p.y;else fallPeak_=std::max(fallPeak_,p.y);
    if(headInFluid && w.recipe.mode!=Mode::Creative){
        p.air=std::max(0.f,p.air-dt);if(p.air==0){drownClock_+=dt;if(drownClock_>=1){p.health-=10;if(p.health<=0)p.deathCause=Traveler::Cause::Drowning;drownClock_-=1;}}
    }else{p.air=std::min(15.f,p.air+dt*4);drownClock_=0;}
    speed=std::hypot(vx_,vz_);stride+=speed*dt*(inFluid?1.45f:2.65f);
    if(costs){
        bool active=speed>.4f&&(std::abs(in.forward)+std::abs(in.side))>.1f;
        bool exerting=active&&sprintLatch_;
        p.hunger=std::max(0.f,p.hunger-dt*(exerting?.10f:active?.045f:.010f));
        p.stamina=std::clamp(p.stamina+dt*(exerting?-7.f-6.f*thermal:in.sprint&&active?0.f:(p.hunger>0?6.f:2.f)-8.f*thermal),0.f,float(Traveler::MeterMax));
        p.mana=std::min(float(Traveler::MeterMax),p.mana+dt*1.5f);
    }
    waterMotion_=WaterMotion::Dry;
    float swimY=p.y+(swim?.20f:.55f);
    if(!p.flying&&(Underwater(w,p.x,swimY,p.z)||InLava(w,p.x,swimY,p.z))){
        const bool diving=vy_<(lava?-.42f:-1.f)&&(in.sneak||(swim&&p.pitch<-.33f));
        if(diving)waterMotion_=WaterMotion::Dive;
        else if(swim)waterMotion_=WaterMotion::Fast;
        else if(speed>.3f||vy_>1.f)waterMotion_=WaterMotion::Slow;
        else waterMotion_=WaterMotion::Tread;
    }
    p.health=std::max(0,p.health);
}
void PlayerMotion::Respawn(VoxelWorld& w){
        *this={};
        auto& p=w.player;
        p.deathCause=Traveler::Cause::Unknown;p.flying=false;p.pitch=0;p.driftVelocity={};
        p.x=w.spawn.x+.5f;p.z=w.spawn.z+.5f;p.y=float(w.spawn.y)+.002f;p.stance=Stance::Standing;
        while(p.y<w.TopY()&&solid(w,p.x,p.y,p.z,p.Height()))p.y+=.5f;
        while(p.y>w.FloorY()+1&&!solid(w,p.x,p.y-.02f,p.z,p.Height())&&w.Water(cell(p.x),cell(p.y),cell(p.z))==0)p.y-=.5f;
        p.bodyTemperature=37;p.thermalDamage=0;p.health=100;p.air=15;p.mana=p.stamina=p.hunger=Traveler::MeterMax;vx_=vy_=vz_=0;fallPeak_=p.y;
}
}
