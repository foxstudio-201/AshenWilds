#include "world/VoxelWorld.h"
#include "world/Weather.h"
#include "world/PlayerMotion.h"
#include "world/Atmosphere.h"
#include "world/LunarOrbits.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <fstream>
#include <iomanip>
#include <ostream>

namespace wilds {
namespace {
constexpr float tau=6.283185307f;
constexpr size_t populationLimit=8192;
bool validPosition(float x,float y,float z){
    return std::isfinite(x)&&atmosphere::validAltitude(y)&&std::isfinite(z)&&std::abs(x)<30000000&&std::abs(z)<30000000&&y>=Bottom-2;
}
float ease(float current,float target,float rate,float dt){return current+(target-current)*(-std::expm1(-rate*dt));}
float fraction(uint32_t h){return float(h>>8)*(1.f/16777216.f);}
bool commandedDive(const RiderInput& input,float pitch){
    if(input.brake||input.forward<-.12f||input.ascend)return false;
    return pitch< -1.40f||(input.forward>.08f&&pitch<-.40f);
}
int skinCount(int breed){
    static const auto counts=[]{
        std::array<int,DragonCount> result{};
        for(int i=0;i<DragonCount;++i){
            result[i]=1;
            std::ifstream in(std::filesystem::path("assets/models/mobs/dragon")/(std::string(DragonBreeds[i].id)+".skins"));
            for(std::string line;std::getline(in,line);)if(!line.empty())++result[i];
        }
        return result;
    }();
    return counts[breed];
}
// Steering rotates the existing air velocity. Gravity and drag change its magnitude;
// positive forward work is supplied by the loaded half of an actual wingbeat.
template<class AdvancePhase>
DragonMotion flyMounted(Dragon& d,const RiderInput& input,float look,float cruise,
                        const std::array<float,3>& wind,float dt,AdvancePhase advancePhase){
    constexpr float gravity=9.81f;
    const float fx=-std::sin(d.yaw),fz=-std::cos(d.yaw);
    float forward=d.vx*fx+d.vz*fz,side=-d.vx*fz+d.vz*fx;
    const float courseSpeed=std::hypot(forward,side);
    const bool rolling=d.Rolling()||(std::abs(input.side)>.08f&&d.y>d.groundY+4);
    const float turnLoad=rolling?0.f:std::clamp(std::abs(d.steering.angle)/1.25f,0.f,1.f);
    const bool drive=input.forward>.08f;
    const bool brakeKey=input.brake||input.forward<-.12f;
    const bool dive=commandedDive(input,look);
    if(!drive&&!dive)look=std::max(0.f,look);
    const float entrySlope=std::atan2(d.vy,std::max(.1f,courseSpeed));
    if(dive){
        d.recentDive=.8f;
        d.pullUpTime=0;
    }else{
        // The camera crosses level over several frames in an actual mouse pull-up.
        d.recentDive=std::max(0.f,d.recentDive-dt);
        if(d.recentDive>0&&look>.10f&&entrySlope<-.22f&&look-entrySlope>.5f){
            d.pullUpTime=std::clamp(2.f*std::abs(d.vy)/gravity,1.15f,3.2f);
            d.recentDive=0;
        }
    }
    const bool pulling=d.pullUpTime>0;
    if(input.descend&&!d.shiftHeld&&d.flare.angle>.25f){
        d.liftingStroke=d.shiftConsumed=true;d.strokeRemaining=tau;d.beatsQueued=0;
        // Begin with open wings at the top of a loaded downstroke.
        d.wing=0;
    }
    if(!input.descend)d.shiftConsumed=false;
    const bool descend=input.descend&&!d.shiftConsumed;
    const bool braking=brakeKey&&!d.liftingStroke;
    const bool flaring=(braking||pulling)&&!d.liftingStroke;
    d.brakePosture=ease(d.brakePosture,braking&&!pulling?1.f:0.f,9.f,dt);
    d.pullUpTime=std::max(0.f,d.pullUpTime-dt);
    const bool neutral=std::abs(input.forward)<.08f&&!input.ascend&&!input.descend;
    const bool nearlyStill=std::hypot(forward,side)<1.2f;
    const bool brakeHover=braking&&!pulling&&nearlyStill&&std::abs(d.vy)<1.2f&&!input.ascend&&!descend;
    const bool banking=turnLoad>.22f&&courseSpeed>3;
    if(rolling)d.recoverStroke=true;
    const bool hold=neutral&&!flaring&&!dive&&!d.liftingStroke&&(std::abs(look)<.18f||nearlyStill)&&
                    (d.holdingAltitude||std::abs(d.vy)<1.f);
    if(hold&&!d.holdingAltitude)d.holdAltitude=d.y;
    d.holdingAltitude=hold;
    const float windForward=wind[0]*fx+wind[2]*fz;
    const float windSide=-wind[0]*fz+wind[2]*fx;
    const int steps=std::max(1,int(std::ceil(dt*120.f)));
    const float h=dt/steps;
    DragonMotion motion=DragonMotion::Glide;
    for(int step=0;step<steps;++step){
        d.flare.Track(flaring?1.f:0.f,13.f,h);
        const float airspeed=std::hypot(std::hypot(forward-windForward,side-windSide),d.vy-wind[1]);
        const float boost=d.flightBoost.angle;
        const float target=cruise*std::lerp(1.f,2.375f,boost);
        const float rest=(neutral?3.4f:std::lerp(1.75f,1.f,boost))*std::lerp(1.f,.48f,turnLoad);
        const bool surplus=airspeed>target*1.12f;
        const bool wantsStroke=!flaring&&(!dive||(drive&&boost>.1f&&!surplus))&&
            (neutral?((hold&&nearlyStill)||((hold||banking||std::abs(look)<.18f)&&d.glideElapsed>=rest)):
             (input.ascend||banking||!surplus)&&(d.glideElapsed>=rest||
              (airspeed<target*.78f&&d.glideElapsed>=std::lerp(.45f,.28f,boost))));
        if(!drive||dive)d.beatsQueued=0;
        if(!d.liftingStroke&&((flaring&&!brakeHover)||rolling||(dive&&surplus))){d.strokeRemaining=0;d.beatsQueued=0;d.glideElapsed=0;}
        else if(d.strokeRemaining<=0&&(d.beatsQueued||brakeHover||wantsStroke||(d.recoverStroke&&drive&&!dive&&d.glideElapsed>=.22f))){
            if(d.beatsQueued)--d.beatsQueued;
            else if(drive&&!dive){
                d.beatsQueued=1+(d.id%3+d.flightBursts++%3)%3;
                if(banking)d.beatsQueued=3;
            }
            // Resume the actual wing phase if a roll or brake interrupted a beat.
            if(d.wing>tau-.0001f)d.wing=0;
            d.strokeRemaining=tau-d.wing;d.recoverStroke=false;
        }
        const bool stroking=d.strokeRemaining>0;
        d.wingPower=ease(d.wingPower,std::lerp(input.ascend?1.2f:1.f,1.65f,boost)*(1.f+.48f*turnLoad),4,h);
        float pulse=0;
        if(stroking){
            const float rate=tau*d.wingPower/d.BeatPeriod();
            const float angle=std::min(d.strokeRemaining,rate*h);
            // Integral of the downstroke, including the portion before the recovery begins.
            const float begin=std::min(tau*.5f,d.wing),end=std::min(tau*.5f,d.wing+angle);
            pulse=.5f*tau*(std::cos(begin)-std::cos(end))/(rate*h);
            advancePhase(angle);
            d.strokeRemaining=std::max(0.f,d.strokeRemaining-angle);
            d.glideElapsed=0;
        }else d.glideElapsed+=h;
        motion=dive&&!braking&&!rolling?DragonMotion::Dive:DragonMotion::Glide;
        if(stroking){
            motion=DragonMotion::Flap;
            if(input.ascend||d.liftingStroke)motion=DragonMotion::Climb;
            else if((hold&&nearlyStill)||brakeHover)motion=DragonMotion::Hover;
        }
        if(braking&&!pulling){
            // Load builds as the wings spread. Apply a bounded force opposite
            // the actual course, including sideslip when the rider turns.
            const float load=std::clamp(d.flare.angle,0.f,1.f);
            const float horizontal=std::hypot(forward,side);
            if(horizontal>0){
                const float drag=.04f*horizontal+load*(1.2f+horizontal*(.13f+.009f*airspeed));
                const float remaining=std::max(0.f,horizontal-h*std::min(drag,.78f*gravity));
                forward*=remaining/horizontal;
                side*=remaining/horizontal;
            }
            const float verticalTarget=3.f*(int(input.ascend)-int(descend));
            const float verticalDrag=.045f+load*(.55f+.022f*airspeed);
            d.vy=ease(d.vy,verticalTarget,verticalDrag,h);
        }else if(hold){
            // Keep drifting in world space even if the rider turns the camera.
            const float speed=std::hypot(forward,side);
            const float coastDrag=std::lerp(.85f,.31f,std::min(1.f,speed/3.f));
            const float drag=std::min(coastDrag,.40f*gravity/std::max(1.f,speed));
            forward=ease(forward,0,drag,h);
            side=ease(side,0,drag,h);
            d.vy=ease(d.vy,std::clamp(2.f*(d.holdAltitude-d.y),-6.f,6.f),5.f,h);
        }else{
            float axial=forward-windForward,lateral=side-windSide;
            float horizontal=std::hypot(axial,lateral);
            if(horizontal>.05f){
                // Bank into the turn over time rather than realigning momentum with the camera.
                float heading=std::atan2(lateral,axial);
                float turn=std::remainder(-heading,tau);
                heading+=std::clamp(turn,-1.4f*h,1.4f*h);
                axial=horizontal*std::cos(heading);lateral=horizontal*std::sin(heading);
            }
            // Apply lift in the vertical plane aligned with the current course, even in a sideslip.
            float up=d.vy-wind[1]-.5f*gravity*h;
            float speed=std::hypot(horizontal,up);
            float angle=std::atan2(up,horizontal);
            if(speed>.01f){
                // Axial roll does no pitch work. Keep trim available at low speed
                // while the wingbeat is suspended, including through inversion.
                const float liftLimit=std::clamp(.26f*speed*speed,rolling?gravity:0.f,37.f+12.f*d.flare.angle);
                const float aim=d.liftingStroke?std::max(.72f,look):look;
                const float lift=std::clamp(2.15f*(aim-angle)*speed+gravity*std::cos(angle),-liftLimit,liftLimit);
                angle=std::clamp(angle+lift*h/speed,-tau*.25f,tau*.25f);
                float airDrag=.0045f+(braking?.014f:.007f)*d.flare.angle;
                speed/=1.f+airDrag*speed*h;
            }
            float nextHorizontal=speed*std::cos(angle);
            float ratio=horizontal>.01f?nextHorizontal/horizontal:0.f;
            forward=(horizontal>.01f?axial*ratio:nextHorizontal)+windForward;
            side=lateral*ratio+windSide;
            d.vy=speed*std::sin(angle)+wind[1]-.5f*gravity*h;
            float thrust=pulse*std::max(0.f,input.forward)*std::clamp((target-airspeed)*1.8f,0.f,std::lerp(13.f,21.f,boost));
            forward+=h*thrust*std::cos(look);
            d.vy+=h*thrust*std::sin(look);
            // At low speed the flapping wings must also support weight. Space/Shift provide
            // vertical control even from a hover when there is little aerodynamic lift.
            float support=std::max(0.f,gravity-.26f*speed*speed);
            if(!dive)d.vy+=h*pulse*support;
            if(d.liftingStroke)d.vy+=h*pulse*10.f;
            else if(input.ascend||descend)
                d.vy=ease(d.vy,forward*std::sin(look)+6.f*(int(input.ascend)-int(descend)),2.1f,h);
        }
        d.flex=ease(d.flex,braking?.65f:stroking?.26f*pulse:0.f,5,h);
    }
    if(d.strokeRemaining<=0)d.liftingStroke=false;
    d.vx=fx*forward-fz*side;d.vz=fz*forward+fx*side;
    const float pathPitch=std::atan2(d.vy,std::max(.1f,std::hypot(forward,side)));
    const float horizontal=std::hypot(forward,side);
    float attitude=std::atan2(d.vy,std::max(2.f,horizontal));
    if(braking&&!pulling){
        const float trim=.47f*d.flare.angle*std::clamp(horizontal/(.55f*cruise),0.f,1.f);
        attitude=std::clamp(.35f*attitude+trim,-.40f,.60f);
    }
    // The chest takes an angle of attack before lift redirects the existing velocity.
    float incidence=d.flare.angle*std::clamp(look-pathPitch,0.f,.65f);
    d.pitch=ease(d.pitch,attitude+(pulling?incidence:0.f),pulling?8.f:3.8f,dt);
    return motion;
}

void chooseWaypoint(const VoxelWorld& w,Dragon& d,bool flying){
    uint32_t seed=Hash(int(d.id),int(++d.routeStep),uint32_t(w.recipe.seed));
    float speed=std::hypot(d.vx,d.vz);
    float heading=speed>1?std::atan2(-d.vx,-d.vz):d.yaw;
    float limit=flying?86.f:15.f;
    float best=-1e8f;
    d.waypointX=d.x;d.waypointZ=d.z;
    for(int i=0;i<16;++i){
        auto h=Hash(i,int(d.routeStep),seed);
        float angle=heading+(fraction(h)*2-1)*(i<8?1.22f:tau*.5f);
        float length=(flying?36.f:4.f)+(flying?42.f:7.f)*fraction(Hash(i,9,h));
        float dx=-std::sin(angle)*length,dz=-std::cos(angle)*length;
        float x=d.x+dx,z=d.z+dz;
        bool loaded=true;
        for(int j=1;j<=4;++j)if(!w.Explored(int(std::floor(d.x+dx*j*.25f)),int(std::floor(d.z+dz*j*.25f)))){loaded=false;break;}
        if(!loaded)continue;
        float score=8*fraction(Hash(i,31,h))-2*std::abs(std::remainder(angle-heading,tau))-
            2*std::max(0.f,std::hypot(x-d.homeX,z-d.homeZ)-limit);
        if(score>best){best=score;d.waypointX=x;d.waypointZ=z;}
    }
    if(best< -1e7f){d.waypointX=d.homeX;d.waypointZ=d.homeZ;}
    d.legTime=flying?12.f:8.f;
    float roll=fraction(Hash(int(d.routeStep),7,seed));
    bool highFlier=d.breed!=1&&d.breed!=10&&d.breed!=11;
    if(flying){
        if(d.cruiseHeight<1)d.cruiseHeight=(highFlier?112.f:65.f)+roll*(highFlier?55.f:32.f);
        else if(d.y>d.groundY+(highFlier?100:50)&&roll<.32f)d.cruiseHeight=22.f+roll*28;
        else if(std::abs(d.y-d.groundY-d.cruiseHeight)<10)
            d.cruiseHeight=(highFlier?82.f:43.f)+roll*(highFlier?96.f:54.f);
    }else if(d.routeStep>1){
        d.groundPause=1.2f+roll*4;
        d.resting=roll>.72f?DragonMotion::Sit:DragonMotion::Idle;
        if(roll>.87f&&eaturm::solarDirection({d.x,d.y,d.z},w.OrbitalDay()).y<-.25f){d.resting=DragonMotion::Sleep;d.groundPause=7+roll*4;}
    }
}
}
DragonSpeeds Dragon::Speeds(int64_t worldSeed) const{
    // Adult walking, running and level cruising speeds, in blocks per second.
    static constexpr DragonSpeeds breedSpeed[]={
        {1.8f,4.3f,8.2f},{1.25f,2.9f,5.6f},{1.8f,4.2f,9.5f},{1.85f,4.4f,9.8f},
        {1.65f,3.9f,8.5f},{1.6f,3.8f,8.1f},{1.7f,4.15f,9.1f},{2.1f,6.4f,0},
        {2.2f,6.9f,0},{1.75f,4.9f,0},{1.4f,3.2f,6.7f},{1.55f,3.6f,7.1f},
        {1.85f,4.7f,8.3f},{1.35f,3.3f,6.8f}
    };
    static_assert(std::size(breedSpeed)==DragonCount);
    const auto base=breedSpeed[breed];
    const uint32_t seed=uint32_t(worldSeed)^uint32_t(uint64_t(worldSeed)>>32);
    auto trait=[&](int gait){return .86f+.28f*fraction(Hash(int(id),breed*3+gait,seed));};
    const float growth=Size();
    return {base.walk*trait(0)*growth,base.run*trait(1)*growth,base.flight*trait(2)*std::sqrt(growth)};
}
float Dragon::BodyRadius() const{
    static constexpr float radius[DragonCount]={1.05f,1.12f,.92f,.98f,.78f,1.20f,1.12f,.42f,.53f,.91f,.29f,.44f,1.08f,1.35f};
    return radius[breed]*Size();
}
float Dragon::BodyHeight() const{
    static constexpr float height[DragonCount]={2.5f,1.75f,1.85f,1.95f,1.52f,2.85f,2.48f,1.15f,1.52f,1.95f,.67f,1.08f,2.40f,2.75f};
    return height[breed]*Size();
}
unsigned Dragon::TreatsNeeded(int64_t seed) const{
    // Ranges follow the species order of DragonBreeds.
    static constexpr std::array<std::pair<unsigned,unsigned>,DragonCount> meals{{
        {4,7},{2,4},{9,14},{10,16},{5,9},{12,18},{13,20},
        {3,5},{6,9},{4,7},{1,3},{4,7},{9,14},{8,13}
    }};
    auto [low,high]=meals[breed];
    return low+Hash(int(id),breed,uint32_t(seed))%(high-low+1);
}
void DragonWingRoll::Step(float axialTravel,float dt,float bank,float pitch){
    if(dt<=0||(axialTravel==0&&angularSpeed==0&&lag==0))return;
    // Angular displacement of the body relative to a wing following it with drag.
    // Use signed travel so crossing +/-pi or reversing does not switch poses instantly.
    constexpr float drag=1.55f;
    const float speed=axialTravel/dt;
    const int steps=std::max(1,int(std::ceil(dt*120.f)));
    const float h=dt/steps;
    for(int i=0;i<steps;++i){
        lag=ease(lag,speed/drag,drag,h);
        const float u=std::clamp((std::abs(lag)-.12f)/(1.26f-.12f),0.f,1.f);
        const float target=std::copysign(u*u*(3.f-2.f*u),lag);
        shoulder.Track(target,16.f,h);
        elbow.Track(shoulder.angle,15.f,h);
        tip.Track(elbow.angle,14.f,h);

        // Integrate a damped chain in the rotating torso frame. Gravity acts
        // in world-down even when inverted. Angular velocity survives reversal.
        const float previous=angularSpeed;
        angularSpeed=ease(previous,speed,14.f,h);
        const float acceleration=(angularSpeed-previous)/h;
        const float attitude=bank-axialTravel*(1.f-float(i+1)/steps);
        const float load=std::min(1.f,std::abs(lag))*std::cos(pitch);
        for(int side=0;side<2;++side){
            float parentAngle=0,parentSpeed=0;
            for(int joint=0;joint<3;++joint){
                auto& link=bend[side][joint];
                const float frequency=8.5f-1.4f*joint;
                const float down=(side?-1.f:1.f)*std::cos(attitude+link.angle)*load;
                const float torque=frequency*frequency*(parentAngle-link.angle)
                    +frequency*1.15f*(parentSpeed-link.velocity)
                    -acceleration*.65f-1.0f*angularSpeed+(5.f+joint)*down;
                link.velocity+=torque*h;
                const float next=link.angle+link.velocity*h;
                const float limit=.21f+.075f*joint;
                link.angle=std::clamp(next,parentAngle-limit,parentAngle+limit);
                if(link.angle!=next)link.velocity=parentSpeed;
                parentAngle=link.angle;parentSpeed=link.velocity;
            }
        }
    }
    if(axialTravel==0&&std::abs(lag)<.001f&&Extent()<.0001f){
        for(const auto& wing:bend)for(const auto& link:wing)
            if(std::abs(link.angle)+std::abs(link.velocity)>.001f)return;
        *this={};
    }
}
void Dragon::Animate(DragonMotion next,float dt){
    if(motion!=next){fadeFrom=weights;motion=next;fade=0;}
    if(fade<1){
        float duration=motion==DragonMotion::Land||motion==DragonMotion::Idle||motion==DragonMotion::Sleep?1.05f:.78f;
        if(motion==DragonMotion::Flap||motion==DragonMotion::Glide||motion==DragonMotion::Hover||motion==DragonMotion::Climb)
            duration=std::clamp(.24f*BeatPeriod(),.14f,.32f);
        if(motion==DragonMotion::Takeoff)duration=.42f*std::sqrt(Size());
        fade=std::min(1.f,fade+dt/duration);
        float t=fade*fade*(3-2*fade);
        for(size_t i=0;i<weights.size();++i)weights[i]=std::lerp(fadeFrom[i],i==size_t(motion)?1.f:0.f,t);
    }
    auto weight=[&](DragonMotion state){return weights[size_t(state)];};
    float air=weight(DragonMotion::Flap)+weight(DragonMotion::Glide)+weight(DragonMotion::Climb);
    float speed=std::clamp(std::hypot(vx,vz)/(14.f*std::sqrt(Size())),0.f,1.f);
    float steer=std::min(1.f,std::abs(bank)*1.8f);
    // The path of the body, including retained momentum, sets the tuck on pull-out.
    const float descent=std::atan2(std::max(0.f,-vy),std::hypot(vx,vz));
    const float slope=std::clamp((descent-.12f)/.98f,0.f,1.f);
    const float tuck=slope*slope*(3.f-2.f*slope);
    const float flight=air+weight(DragonMotion::Dive);
    diveTuck.Track(flight*tuck*(1.f-flare.angle),10.f,dt);
    float spread=flight*(.58f-.16f*speed+.24f*steer+.20f*wingLoad.angle)*(1.f-tuck)+
                 .67f*weight(DragonMotion::Takeoff)+.78f*weight(DragonMotion::Hover)+.86f*weight(DragonMotion::Land);
    finSpread.Track(std::lerp(std::clamp(spread,0.f,.88f),1.f,flare.angle),9.f,dt);
}
void VoxelWorld::AddDragon(int breed,float x,float y,float z,int coat,bool hatch){
    Dragon d;
    d.id=nextDragon_++;d.breed=breed;d.coat=coat>=0?coat:int(Hash(int(x),int(z),Hash(int(d.id),breed,uint32_t(recipe.seed)))%skinCount(breed));d.x=d.homeX=x;d.y=d.groundY=y;d.z=d.homeZ=z;
    d.age=hatch?0.f:300.f;d.yaw=float(Hash(int(x),int(z),d.id)%360)*tau/360;
    d.female=(Hash(int(d.id),breed,uint32_t(recipe.seed))&1)!=0;
    d.travelTime=5+d.id%8;d.gaze.glanceIn=4+float(Hash(int(d.id),17,uint32_t(recipe.seed))%11);
    d.callIn=3+d.id%11;dragons.push_back(d);
}
bool VoxelWorld::UseDragonEgg(Block item,Cell space){
    int spawn=DragonSpawnIndex(item),hatch=DragonHatchIndex(item);
    if((spawn<0&&hatch<0)||!Inside(space.x,space.y,space.z)||!Explored(space.x,space.z)||dragons.size()+nests.size()>=populationLimit)return false;
    auto& stack=player.belt[player.selected];
    if(stack.type!=item||stack.amount<=0)return false;
    Dragon bounds;bounds.breed=spawn>=0?spawn:0;
    Block base=Get(space.x,space.y-1,space.z);
    if(!IsSolid(base)||!PlayerMotion::ClearBody(*this,space.x+.5f,space.y,space.z+.5f,hatch>=0?.38f:bounds.BodyRadius(),hatch>=0?1.f:bounds.BodyHeight())||
       Water(space.x,space.y,space.z)||Lava(space))return false;
    for(auto& n:nests)if(n.x==space.x&&n.y==space.y&&n.z==space.z)return false;
    if(hatch>=0)nests.push_back({hatch,space.x,space.y,space.z,60.f});
    else AddDragon(spawn,space.x+.5f,float(space.y),space.z+.5f);
    if(recipe.mode!=Mode::Creative&&--stack.amount==0)stack={};
    return true;
}
std::array<float,3> VoxelWorld::AirVelocity(float x,float y,float z) const{
    const float density=1.f-atmosphere::spaceFraction(y);
    if(density==0)return {};
    auto weather=WeatherAt(x,z);
    float wind=(.65f+weather.wind*4.8f)*(1+.12f*std::sin(float(std::fmod(weatherTime,5000.0))*.65f+x*.06f+z*.03f));
    std::array<float,3> air{WindX*wind,0,WindZ*wind};
    for(const auto& wake:wakes){
        float dx=x-wake.x,dy=(y-wake.y)*.8f,dz=z-wake.z,r=wake.radius;
        float falloff=1-(dx*dx+dy*dy+dz*dz)/(r*r);
        if(falloff<=0)continue;
        float v=wake.strength*falloff*falloff*(1-wake.age/2.f);
        air[0]+=v*dx/r*.55f;air[1]-=v;air[2]+=v*dz/r*.55f;
    }
    for(float& component:air)component*=density;
    return air;
}
DragonSight VoxelWorld::DragonVision(Dragon& d,DragonGaze& gaze,float dt,const DragonEyes& eyes,const DragonSight* other){
    gaze.glanceIn-=dt;gaze.sense-=dt;gaze.attention-=dt;
    DragonSight best{};
    float nearest=float(Chunk*Chunk);int priority=-1;
    bool scan=gaze.sense<=0;
    if(scan)gaze.sense=.30f+float(d.id%5)*.05f;
    bool busy=gaze.focus!=DragonFocus::None&&gaze.attention>0;
    if(gaze.focus!=DragonFocus::None&&!busy){
        gaze.focus=DragonFocus::None;gaze.attention=-1.f;gaze.sense=.38f;
        return {};
    }
    if(!busy&&!scan)return {};
    bool curious=!busy&&gaze.glanceIn<=0&&scan;
    if(curious){
        ++gaze.scan;
        gaze.glanceIn=10.f+16.f*fraction(Hash(int(d.id),int(gaze.scan),uint32_t(recipe.seed)^(other?0x9d731u:0u)));
    }
    float heading=d.yaw+gaze.lookYaw.angle,vertical=d.pitch+gaze.lookPitch.angle;
    MobView view{{d.x,d.y+1.05f*d.Size(),d.z},{-std::sin(heading)*std::cos(vertical),std::sin(vertical),-std::cos(heading)*std::cos(vertical)}};
    if(eyes)if(auto rig=eyes(d,other!=nullptr))view=*rig;
    auto consider=[&](DragonSight s){
        if(other&&other->kind==s.kind&&other->id==s.id)return;
        bool same=s.kind==gaze.focus&&s.id==gaze.subject;
        if(!scan&&!same)return;
        if(!s.enemy&&((busy&&!same)||(!busy&&!curious)))return;
        float dx=s.x-d.x,dz=s.z-d.z,dy=s.y-(d.y+1.05f*d.Size());
        float dist=dx*dx+dy*dy+dz*dz;
        int rank=s.enemy?2:same?1:0;
        if(dist>float(Chunk*Chunk)||rank<priority||(rank==priority&&dist>=nearest))return;
        if(!same&&!view.InView(s.x,s.y,s.z))return;
        if((scan||!same)&&!ClearDropPath(view.eye,{s.x,s.y,s.z}))return;
        best=s;priority=rank;nearest=dist;
    };
    if(scan||gaze.focus==DragonFocus::Goblin)
        for(auto& g:goblins)if(g.health>0)consider({DragonFocus::Goblin,g.id,g.x,g.y+Goblin::Eye,g.z,d.age>=12});
    if(player.health>0)consider({DragonFocus::Player,0,player.x,player.y+player.Eye(),player.z,!d.tamed&&d.provoked>0&&recipe.mode!=Mode::Creative});
    if(curious||gaze.focus==DragonFocus::Dragon||gaze.focus==DragonFocus::Animal){
        for(auto& other:dragons)if(other.id!=d.id)consider({DragonFocus::Dragon,other.id,other.x,other.y+other.Size(),other.z});
        for(auto& [i,a]:animals){if(a.health>0)consider({DragonFocus::Animal,uint32_t(i),a.x,a.y+.7f,a.z});}
    }
    if(best.kind==DragonFocus::None){gaze.focus=DragonFocus::None;return {};}
    if(best.kind!=gaze.focus||best.id!=gaze.subject){
        gaze.attention=.65f+float((gaze.scan+d.id)%5)*.13f;
        if(!other&&!best.enemy&&d.travel==DragonTravel::Ground&&d.gesture==DragonGesture::None){
            d.gesture=DragonGesture::Curious;d.gestureTime=0;
        }
    }
    if(best.enemy)gaze.attention=2.f;
    gaze.focus=best.kind;gaze.subject=best.id;
    return best;
}
void VoxelWorld::PairBreedingDragons(){
    std::array<std::vector<Dragon*>,DragonCount> males;
    auto available=[&](const Dragon& d){
        return d.age>=300&&d.breedCooldown==0&&d.health>=Dragon::MaxHealth/2&&d.travel==DragonTravel::Ground&&
            std::hypot(player.x-d.x,player.z-d.z)<100&&Explored(int(std::floor(d.x)),int(std::floor(d.z)));
    };
    for(auto& d:dragons)if(!d.female&&available(d))males[d.breed].push_back(&d);
    for(auto& d:dragons){
        if(!d.female||!available(d)||males[d.breed].empty())continue;
        if(nests.size()+dragons.size()>=populationLimit)break;
        auto& suitors=males[d.breed];
        auto it=std::find_if(suitors.begin(),suitors.end(),[&](const Dragon* m){
            return m->breedCooldown==0&&std::hypot(std::hypot(d.x-m->x,d.z-m->z),d.y-m->y)<12&&
                ClearDropPath({d.x,d.y+d.Size(),d.z},{m->x,m->y+m->Size(),m->z});
        });
        if(it==suitors.end())continue;
        int x=int(std::floor(d.x)),z=int(std::floor(d.z)),y=int(std::ceil(d.y-.05f));
        if(std::any_of(nests.begin(),nests.end(),[&](const auto& n){return std::hypot(float(n.x-x),float(n.z-z))<5;}))continue;
        for(auto [dx,dz]:std::array<std::pair<int,int>,4>{{{1,0},{0,1},{-1,0},{0,-1}}}){
            int bx=x+dx,bz=z+dz;
            if(!Explored(bx,bz)||!IsSolid(Get(bx,y-1,bz))||Get(bx,y,bz)!=Block::Air||Water(bx,y,bz)||Lava({bx,y,bz}))continue;
            nests.push_back({BreedHatchKind(d.breed),bx,y,bz,60});
            d.breedCooldown=(*it)->breedCooldown=float(DaySeconds*DaysPerSeason);
            break;
        }
    }
}
void VoxelWorld::BurstPlasma(const PlasmaBolt& bolt,std::array<float,3> normal,uint32_t struckDragon){
    const auto [x,y,z]=bolt.position;
    bool heavy=bolt.heavy;
    float radius=(heavy?3.6f:2.25f)+3.25f*bolt.power;
    int reach=int(std::ceil(radius));
    int cx=int(std::floor(x)),cy=int(std::floor(y)),cz=int(std::floor(z));
    uint32_t seed=Hash(cx,cz,bolt.caster^uint32_t(cy));
    plasmaBursts.push_back({x,y,z,radius,0,bolt,normal,seed});
    int seen=0,limit=std::min(heavy?40:24,256-int(plasmaFragments.size()));
    size_t start=plasmaFragments.size();
    for(int bz=cz-reach;bz<=cz+reach;++bz)for(int bx=cx-reach;bx<=cx+reach;++bx){
        if(!Explored(bx,bz))continue;
        for(int by=std::max(FloorY()+1,cy-reach);by<=std::min(TopY(),cy+reach);++by){
            float dx=bx+.5f-x,dy=by+.5f-y,dz=bz+.5f-z;
            if(dx*dx+dy*dy+dz*dz>radius*radius)continue;
            Block b=Get(bx,by,bz);
            if(b==Block::Air||b==Block::Bedrock||b==Block::Shrine||b==Block::Water||b==TerrainLava)continue;
            if(!Set({bx,by,bz},Block::Air)||!IsSolid(b)||limit<=0)continue;
            uint32_t h=Hash(bx,bz,seed^uint32_t(by));
            int slot=seen<limit?seen:int(h%unsigned(seen+1));
            ++seen;
            if(slot>=limit)continue;
            auto noise=[&](int lane){return fraction(Hash(lane,by,h));};
            float kick=(heavy?5.f:4.f)+2.8f*noise(1);
            float horizontal=std::max(.45f,std::hypot(dx,dz));
            PlasmaFragment fragment{b,{bx+.5f,by+.5f,bz+.5f},
                {dx/horizontal*kick+normal[0]*2,4.6f+noise(2)*5.5f,dz/horizontal*kick+normal[2]*2},
                .18f+.45f*noise(3),(noise(4)-.5f)*13.f,0,1.15f+noise(5)*1.3f};
            if(start+slot==plasmaFragments.size())plasmaFragments.push_back(fragment);
            else plasmaFragments[start+slot]=fragment;
        }
    }
    auto damage=[&](float px,float py,float pz){
        float distance=std::hypot(std::hypot(px-x,pz-z),py-y);
        return int(std::round(((heavy?24.f:13.f)+27.f*bolt.power)*std::clamp(1-distance/(radius+1),0.f,1.f)));
    };
    const Dragon* caster=FindDragon(bolt.caster);
    if(bolt.caster!=mountedDragon&&(!caster||!caster->tamed)&&recipe.mode!=Mode::Creative&&player.health>0){
        int hit=damage(player.x,player.y+player.Height()*.5f,player.z);
        if(hit){int before=player.health;player.Hit(hit,Traveler::Cause::Plasma);if(player.health<before)DefendOwner(DragonFocus::Dragon,bolt.caster);}
    }
    for(size_t i=goblins.size();i-->0;){
        auto& g=goblins[i];int hit=std::min(g.health,damage(g.x,g.y+Goblin::Eye*.7f,g.z));
        if(!hit)continue;
        g.health-=hit;
        damageNumbers.push_back({g.x,g.y+Goblin::Eye,g.z,0,0,hit,false});
        FinishGoblinHit(goblins.begin()+i,x,y,z);
    }
    for(auto& d:dragons)if(d.id!=bolt.caster&&d.health>0){
        float dx=x-d.x,dz=z-d.z,span=std::hypot(dx,dz);
        float edge=span>0?std::min(1.f,d.BodyRadius()/span):0.f;
        int hit=std::min(d.health,d.id==struckDragon?damage(x,y,z):
            damage(d.x+dx*edge,std::clamp(y,d.y,d.y+d.BodyHeight()),d.z+dz*edge));
        if(hit){
            d.health-=hit;
            damageNumbers.push_back({d.x,d.y+d.BodyHeight(),d.z,0,0,hit,false});
            dragonSounds.push_back({d.breed,d.health?DragonCall::Hurt:DragonCall::Death,d.id,d.x,d.y,d.z});
        }
    }
    for(auto& [id,a]:animals)if(a.health>0)a.health=std::max(0,a.health-damage(a.x,a.y+.65f,a.z));
}
void VoxelWorld::StepPlasma(float dt,const DragonRay& raycast){
    for(auto& burst:plasmaBursts)burst.age+=dt;
    std::erase_if(plasmaBursts,[](const auto& burst){return burst.age>=PlasmaBurst::SmokeLifetime;});
    for(auto& f:plasmaFragments){
        f.age+=dt;
        int steps=std::max(1,int(std::ceil(dt/.02f)));
        float step=dt/steps;
        for(int i=0;i<steps;++i){
            f.velocity[1]-=19.f*step;
            for(int axis:{0,2,1}){
                auto next=f.position;
                next[axis]+=f.velocity[axis]*step;
                float probe=next[axis]+std::copysign(f.size*.48f,f.velocity[axis]);
                auto edge=next;edge[axis]=probe;
                int bx=int(std::floor(edge[0])),by=int(std::floor(edge[1])),bz=int(std::floor(edge[2]));
                Block b=Get(bx,by,bz);
                if(IsSolid(b)&&edge[1]-by<=BlockSurface(b,edge[0]-bx,edge[2]-bz)&&edge[1]-by>=BlockBottom(b,edge[0]-bx,edge[2]-bz)){
                    f.velocity[axis]*=-.27f;
                    if(axis==1){f.velocity[0]*=.74f;f.velocity[2]*=.74f;}
                }else f.position=next;
            }
        }
    }
    std::erase_if(plasmaFragments,[](const auto& f){return f.age>=f.lifetime;});
    for(auto& bolt:plasmaBolts){
        float travel=std::min(dt,bolt.life);
        const auto& v=bolt.velocity;
        float speed=std::hypot(std::hypot(v[0],v[2]),v[1]),length=speed*travel;
        int steps=std::max(1,int(std::ceil(length/.12f)));
        auto origin=bolt.position;
        std::array<float,3> direction{};
        for(int j=0;j<3&&speed>0;++j)direction[j]=v[j]/speed;
        uint32_t direct=0;
        float nearest=length;
        for(const auto& target:dragons){
            if(target.health<=0||target.id==bolt.caster)continue;
            auto distance=raycast?raycast(target,origin,direction):std::nullopt;
            if(!distance){
                // Unrendered dragons use their gameplay body cylinder.
                float dx=origin[0]-target.x,dz=origin[2]-target.z;
                float low=0,high=nearest;
                float a=direction[0]*direction[0]+direction[2]*direction[2];
                float b=dx*direction[0]+dz*direction[2],c=dx*dx+dz*dz-target.BodyRadius()*target.BodyRadius();
                if(a>1.e-7f){
                    float disc=b*b-a*c;if(disc<0)continue;
                    low=std::max(low,(-b-std::sqrt(disc))/a);high=std::min(high,(-b+std::sqrt(disc))/a);
                }else if(c>0)continue;
                if(std::abs(direction[1])>1.e-6f){
                    float bottom=(target.y-origin[1])/direction[1],top=(target.y+target.BodyHeight()-origin[1])/direction[1];
                    low=std::max(low,std::min(bottom,top));high=std::min(high,std::max(bottom,top));
                }else if(origin[1]<target.y||origin[1]>target.y+target.BodyHeight())continue;
                if(low>high)continue;
                distance=low;
            }
            if(*distance>=0&&*distance<=nearest){nearest=*distance;direct=target.id;}
        }
        for(int i=0;i<steps;++i){
            auto& p=bolt.position;
            const auto prev=p;
            float along=std::min(nearest,length*float(i+1)/steps);
            for(int j=0;j<3;++j)p[j]=origin[j]+direction[j]*along;
            int x=int(std::floor(p[0])),y=int(std::floor(p[1])),z=int(std::floor(p[2]));
            if(!Explored(x,z)||y<FloorY()){bolt.life=0;break;}
            auto b=Get(x,y,z);
            bool hit=IsSolid(b)&&p[1]-y<=BlockSurface(b,p[0]-x,p[2]-z)&&p[1]-y>=BlockBottom(b,p[0]-x,p[2]-z);
            bool hitTerrain=hit;
            if(!hit)hit=std::any_of(goblins.begin(),goblins.end(),[&](const Goblin& g){
                return p[1]>g.y&&p[1]<g.y+Goblin::Height&&std::hypot(p[0]-g.x,p[2]-g.z)<Goblin::Radius+.12f;
            });
            if(!hit&&bolt.caster!=mountedDragon&&recipe.mode!=Mode::Creative&&player.health>0)
                hit=p[1]>player.y&&p[1]<player.y+player.Height()&&std::hypot(p[0]-player.x,p[2]-player.z)<PlayerMotion::BodyRadius+.12f;
            uint32_t struck=!hit&&along>=nearest?direct:0;
            if(hit||struck){
                float speed=std::max(.001f,std::hypot(std::hypot(v[0],v[2]),v[1]));
                std::array<float,3> normal{-v[0]/speed,-v[1]/speed,-v[2]/speed};
                if(hitTerrain){
                    if(int(std::floor(prev[0]))!=x)normal={std::copysign(1.f,-v[0]),0,0};
                    else if(int(std::floor(prev[2]))!=z)normal={0,0,std::copysign(1.f,-v[2])};
                    else normal={0,std::copysign(1.f,-v[1]),0};
                }
                BurstPlasma(bolt,normal,struck);bolt.life=0;break;
            }
        }
        bolt.life-=dt;
    }
    std::erase_if(plasmaBolts,[](const auto& bolt){return bolt.life<=0;});
}
const Dragon* VoxelWorld::Mount() const{
    if(!mountedDragon)return nullptr;
    auto it=std::find_if(dragons.begin(),dragons.end(),[&](const Dragon& d){return d.id==mountedDragon;});
    return it==dragons.end()?nullptr:&*it;
}

const Dragon* VoxelWorld::FindDragon(uint32_t id) const{
    for(const auto& dragon:dragons)if(dragon.id==id&&dragon.health>0)return &dragon;
    return nullptr;
}
static DragonSight commandTarget(const VoxelWorld& w,DragonFocus kind,uint32_t id){
    if(kind==DragonFocus::Goblin){
        for(auto& g:w.goblins)if(g.id==id&&g.health>0)return {kind,id,g.x,g.y+Goblin::Eye,g.z,true};
    }else if(kind==DragonFocus::Animal){
        auto it=w.animals.find(int(id));
        if(it!=w.animals.end()&&it->second.health>0){auto& a=it->second;return {kind,id,a.x,a.y+.7f,a.z,true};}
    }else if(kind==DragonFocus::Dragon){
        if(auto d=w.FindDragon(id))return {kind,id,d->x,d->y+.6f*d->BodyHeight(),d->z,true};
    }
    return {};
}
bool VoxelWorld::SetDragonOrder(uint32_t id,DragonOrder order,DragonFocus target,uint32_t targetId){
    for(auto& d:dragons)if(d.id==id&&d.health>0&&d.tamed){
        if(order==DragonOrder::Attack&&(commandTarget(*this,target,targetId).kind==DragonFocus::None||
            (target==DragonFocus::Dragon&&targetId==id)))return false;
        d.returningToOwner=false;
        d.order=order;d.quarry=order==DragonOrder::Attack?target:DragonFocus::None;d.quarryId=targetId;
        d.homeX=d.x;d.homeZ=d.z;d.groundPause=d.hoverTime=d.settle=0;d.legTime=0;
        if(order==DragonOrder::Roam)d.travelTime=0;
        return true;
    }
    return false;
}
void VoxelWorld::DefendOwner(DragonFocus attacker,uint32_t id){
    for(auto& d:dragons)if(d.tamed&&d.order==DragonOrder::Guard&&!(attacker==DragonFocus::Dragon&&id==d.id)){
        d.quarry=attacker;d.quarryId=id;d.bite=0;d.groundPause=0;
    }
}
bool VoxelWorld::RecallDragon(uint32_t id){
    for(auto& d:dragons)if(d.id==id&&d.tamed&&d.health>0&&id!=mountedDragon){
        if(std::hypot(d.x-player.x,d.z-player.z)<=20*Chunk){
            SetDragonOrder(id,DragonOrder::Follow);
            d.returningToOwner=true;
            return true;
        }
        for(int i=0;i<64;++i){
            float a=i*2.39996f,r=3.5f+i*.14f,x=player.x+r*std::cos(a),z=player.z+r*std::sin(a);
            int bx=int(std::floor(x)),bz=int(std::floor(z));
            if(!Explored(bx,bz))continue;
            for(int by=int(std::floor(player.y))+3;by>=std::max(FloorY(),int(player.y)-6);--by){
                Block ground=BodyMaterial(bx,by,bz);
                if(!IsSolid(ground))continue;
                float y=by+BlockSurface(ground,x-bx,z-bz);
                if(!PlayerMotion::ClearBody(*this,x,y,z,d.BodyRadius(),d.BodyHeight())||Lava({bx,int(std::floor(y)),bz}))continue;
                bool occupied=false;
                for(auto& other:dragons)if(other.id!=id&&std::abs(other.y-y)<d.BodyHeight()&&std::hypot(other.x-x,other.z-z)<other.BodyRadius()+d.BodyRadius()){occupied=true;break;}
                if(occupied)continue;
                summonEffects.push_back({d.x,d.y,d.z});summonEffects.push_back({x,y,z});
                d.x=x;d.y=d.groundY=y;d.z=z;d.vx=d.vy=d.vz=d.bank=d.pitch=d.riderRoll=d.riderRollRate=0;d.wingRoll={};
                d.travel=DragonTravel::Ground;d.travelTime=8;d.roll={};d.survey=0;
                return SetDragonOrder(id,DragonOrder::Follow);
            }
        }
    }
    return false;
}
bool VoxelWorld::UseDragon(uint32_t id){
    if(mountedDragon||!player.health)return false;
    for(auto& d:dragons)if(d.id==id&&d.health>0){
        if(std::hypot(std::hypot(d.x-player.x,d.z-player.z),d.y-player.y)>4.8f||
           !ClearDropPath({player.x,player.y+player.Eye(),player.z},{d.x,d.y+d.Size(),d.z}))return false;
        auto& stack=player.belt[player.selected];
        if(!d.tamed){
            if(stack.type!=DragonTreat||stack.amount<=0)return false;
            if(d.feedCooldown>0||d.provoked>0)return true;
            ++d.trust;
            d.tamed=d.trust>=d.TreatsNeeded(recipe.seed);
            d.feedCooldown=1.05f;
            d.gaze={};d.rightGaze={};
            if(recipe.mode!=Mode::Creative&&--stack.amount==0)stack={};
            const auto temper=DragonBreeds[d.breed].temper;
            float chance=temper==DragonTemper::Territorial?.34f:temper==DragonTemper::Wary?.11f:.16f;
            bool hostile=!d.tamed&&recipe.mode!=Mode::Creative&&d.age>=12&&
                fraction(Hash(int(d.id),int(d.trust),uint32_t(recipe.seed)^0x42ac67u))<chance;
            d.provoked=hostile?4.5f:0.f;
            d.gesture=hostile?DragonGesture::Call:DragonGesture::Curious;d.gestureTime=0;
            if(d.travel==DragonTravel::Ground){d.groundPause=8;d.resting=DragonMotion::Idle;d.travelTime=12;}
            return true;
        }
        if(stack.type==DragonTreat&&stack.amount&&d.hunger<96){
            if(d.feedCooldown<=0){d.hunger=std::min(100.f,d.hunger+18);d.feedCooldown=1;
                if(recipe.mode!=Mode::Creative&&--stack.amount==0)stack={};}
            return true;
        }
        if(!d.CanCarry())return false;
        mountedDragon=id;riderInput={};player.flying=false;player.stance=Stance::Standing;
        player.yaw=-d.yaw;d.gaze={};d.rightGaze={};d.chargeTime=d.heldCharge=d.plannedCharge=0;d.chargingStaff=false;
        return true;
    }
    return false;
}

bool VoxelWorld::DismountDragon(){
    auto* d=Mount();
    if(!d)return false;
    for(float radius:{1.8f,2.7f,3.6f})for(int i=0;i<8;++i){
        float a=d->yaw+i*tau/8;
        float x=d->x+radius*std::cos(a),z=d->z-radius*std::sin(a);
        if(!Explored(int(std::floor(x)),int(std::floor(z))))continue;
        float y=d->y;
        if(d->travel==DragonTravel::Ground){
            const int bx=int(std::floor(x)),bz=int(std::floor(z));
            bool supported=false;
            for(int by=int(std::floor(y+1.2f));by>=int(std::floor(y-1.5f))-1;--by){
                Block block=BodyMaterial(bx,by,bz);
                if(!IsSolid(block))continue;
                float surface=by+BlockSurface(block,x-bx,z-bz);
                if(surface>d->y+1.2f||surface<d->y-1.5f)continue;
                if(!PlayerMotion::ClearBody(*this,x,surface,z,PlayerMotion::BodyRadius,player.Height()))continue;
                y=surface;supported=true;break;
            }
            if(!supported)continue;
        }
        if(!PlayerMotion::ClearBody(*this,x,y,z,PlayerMotion::BodyRadius,player.Height()))continue;
        player.x=x;player.y=y;player.z=z;player.driftVelocity={d->vx,d->vy,d->vz};mountedDragon=0;riderInput={};
        return true;
    }
    return false;
}

bool VoxelWorld::CommandDragon(bool hold){
    if(!mountedDragon||player.belt[player.selected].type!=DragonStaff)return false;
    for(auto& d:dragons)if(d.id==mountedDragon){
        if(d.breathCooldown>0||d.chargeTime>0||d.bite>0)return false;
        if(d.breed==NightFury){
            d.chargingStaff=hold&&d.tamed;d.heldCharge=d.plannedCharge=0;
            d.heavyBlast=!d.chargingStaff&&riderInput.fast;
            d.chargeTime=Dragon::PlasmaWindup;
            d.gesture=DragonGesture::Breath;
        }else{
            d.gesture=DragonGesture::Bite;d.bite=1.15f;
            float best=3.6f*d.Size();
            auto closer=[&](float x,float y,float z){
                float dx=x-d.x,dz=z-d.z,dy=y-d.y-d.Size();
                float distance=std::hypot(std::hypot(dx,dz),dy);
                if(distance>=best||-dx*std::sin(d.yaw)-dz*std::cos(d.yaw)<=.35f*distance||
                   !ClearDropPath({d.x,d.y+d.Size(),d.z},{x,y,z}))return false;
                best=distance;
                return true;
            };
            auto closest=goblins.end();
            for(auto it=goblins.begin();it!=goblins.end();++it)
                if(it->health>0&&closer(it->x,it->y+Goblin::Eye,it->z))closest=it;
            Dragon* rival=nullptr;
            for(auto& other:dragons)if(other.id!=d.id&&other.health>0&&closer(other.x,other.y+.5f*other.BodyHeight(),other.z))rival=&other;
            if(rival){
                DamageMob(rival->health,StoneAxe,rival->x,rival->y+rival->BodyHeight(),rival->z,false);
                dragonSounds.push_back({rival->breed,rival->health?DragonCall::Hurt:DragonCall::Death,rival->id,rival->x,rival->y,rival->z});
            }else if(closest!=goblins.end()){
                DamageMob(closest->health,StoneAxe,closest->x,closest->y+Goblin::Eye,closest->z,false);
                FinishGoblinHit(closest,d.x,d.y,d.z);
            }
        }
        d.gestureTime=0;
        if(!d.chargingStaff&&recipe.mode!=Mode::Creative)player.belt[player.selected].Wear();
        return true;
    }
    return false;
}

void VoxelWorld::StepDragons(float seconds,std::optional<std::array<float,3>> riddenMuzzle,const DragonBodyFits& bodyFits,const DragonEyes& eyes,const DragonRay& raycast){
    float dt=std::clamp(seconds,0.f,.15f);
    dragonSounds.clear();
    if(!dt)return;
    StepPlasma(dt,raycast);
    for(auto& corpse:dragonCorpses)corpse.age+=dt;
    std::erase_if(dragonCorpses,[](const DragonCorpse& corpse){return corpse.age>=corpse.restTime+GoblinCorpse::SinkTime;});
    for(auto& wake:wakes){wake.age+=dt;wake.y-=dt*2.2f;wake.radius+=dt*1.8f;wake.x+=WindX*dt;wake.z+=WindZ*dt;}
    std::erase_if(wakes,[](const DragonWake& wake){return wake.age>=2;});
    for(size_t i=0;i<nests.size();){
        auto& n=nests[i];
        if(!Explored(n.x,n.z)||std::hypot(n.x-player.x,n.z-player.z)>112){++i;continue;}
        if(!IsSolid(Get(n.x,n.y-1,n.z))){
            Drop({n.x,n.y,n.z},DragonHatchItem(n.kind));
        }else if((n.remaining-=dt)>0||!PlayerMotion::ClearBody(*this,n.x+.5f,n.y,n.z+.5f,.38f,1.f)){
            n.remaining=std::max(0.f,n.remaining);++i;continue;
        }else AddDragon(HatchBreed(n.kind),n.x+.5f,float(n.y),n.z+.5f,StingerVariantEgg(n.kind)?n.kind-FirstStingerHatch+1:-1,true);
        nests.erase(nests.begin()+i);
    }
    dragonSearch_-=dt;
    if(dragonSearch_<=0&&dragons.size()+nests.size()<populationLimit){
        dragonSearch_=4;
        if(SeasonIndex()==0)PairBreedingDragons();
        int gx=int(std::floor(player.x/96)),gz=int(std::floor(player.z/96));
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
            ChunkPos sector{gx+dx,gz+dz};
            auto h=Hash(sector.first,sector.second,uint32_t(recipe.seed)^0xb8c31f4du);
            if(h%5||dragonSites_.contains(sector))continue;
            int x=sector.first*96+12+int((h>>8)%72),z=sector.second*96+12+int((h>>16)%72);
            float distance=std::hypot(player.x-x,player.z-z);
            if(distance<23||distance>75||!Explored(x,z))continue;
            Block floor;float y=RainSurface(x,z,floor);
            if(!IsSolid(floor)||y+8>=TopY())continue;
            int breed=int((h>>5)%DragonCount);
            AddDragon(breed,x+.5f,y,z+.5f);dragonSites_.insert(sector);
            if(SeasonIndex()==0&&(h>>19)%4==0&&dragons.size()+nests.size()<populationLimit){
                int mx=x+5,mz=z+2;Block support;
                if(Explored(mx,mz)){
                    float my=RainSurface(mx,mz,support);
                    if(std::abs(my-y)<3&&IsSolid(support)&&!TreePart(support)&&!IsCanopy(support)&&PlayerMotion::ClearBody(*this,mx+.5f,my,mz+.5f,.48f,2.f)){
                        bool female=!dragons.back().female;
                        AddDragon(breed,mx+.5f,my,mz+.5f);dragons.back().female=female;
                    }
                }
            }
            break;
        }
    }
    std::erase_if(summonEffects,[dt](SummonEffect& e){e.age+=dt;return e.age>1.35f;});
    for(auto& d:dragons){
        if(!d.health)continue;
        d.age+=dt;
        if(d.tamed)d.hunger=std::max(0.f,d.hunger-dt*(d.travel==DragonTravel::Ground?.006f:.022f));
        d.feedCooldown=std::max(0.f,d.feedCooldown-dt);
        d.crestAfterglow=std::max(0.f,d.crestAfterglow-dt/Dragon::CrestFadeSeconds);
        d.breedCooldown=std::max(0.f,d.breedCooldown-dt);
        const float ownerDistance=std::hypot(d.x-player.x,d.z-player.z);
        const bool controlled=d.tamed&&d.id!=mountedDragon&&d.order!=DragonOrder::Roam;
        const bool follow=controlled&&(d.order==DragonOrder::Follow||d.order==DragonOrder::Guard);
        if(!follow||(ownerDistance<7.f&&std::abs(d.y-player.y)<7.f))d.returningToOwner=false;
        if((!d.returningToOwner&&ownerDistance>(controlled?20.f*Chunk:112.f))||(!controlled&&!Explored(int(std::floor(d.x)),int(std::floor(d.z))))){
            d.chargeTime=d.plannedCharge=d.heldCharge=0;d.chargingStaff=false;
            continue;
        }
        d.phase+=dt/std::sqrt(d.Size());d.wingClock+=dt*d.wingPower/std::sqrt(d.Size());
        d.strideClock+=dt*std::clamp(std::hypot(d.vx,d.vz)/(d.motion==DragonMotion::Run||d.runningLaunch?3.7f:1.6f),.12f,1.8f)/d.Size();
        d.breathCooldown=std::max(0.f,d.breathCooldown-dt);
        d.bite=std::max(0.f,d.bite-dt);d.provoked=std::max(0.f,d.provoked-dt);d.gestureTime+=dt;
        if(d.gestureTime>3.8f)d.gesture=DragonGesture::None;
        d.settle=std::max(0.f,d.settle-dt);d.legTime-=dt;d.groundPause=std::max(0.f,d.groundPause-dt);
        float clock=float(std::fmod(weatherTime,100000.0))+d.id*1.79f;
        float size=d.Size();
        const auto speeds=d.Speeds(recipe.seed);
        const bool ridden=d.id==mountedDragon;
        const bool boost=ridden&&riderInput.fast&&riderInput.forward>.08f&&!riderInput.brake&&
            (d.travel==DragonTravel::Cruising||d.travel==DragonTravel::Climbing);
        d.flightBoost.Track(boost?1.f:0.f,2.7f,dt);
        if(!ridden||d.travel!=DragonTravel::Cruising){
            d.brakePosture=ease(d.brakePosture,0.f,9.f,dt);
            d.holdingAltitude=d.recoverStroke=false;
            d.strokeRemaining=0;d.beatsQueued=0;d.glideElapsed=1;
            d.liftingStroke=d.shiftConsumed=false;
            d.recentDive=d.pullUpTime=0;
            const float open=d.travel==DragonTravel::Approaching?std::clamp((6.f*size-d.y+d.landingY)/(3.f*size),0.f,1.f):0.f;
            d.flare.Track(open,9.f,dt);
        }
        d.contactTime=std::max(0.f,d.contactTime-dt);
        if(d.travel!=DragonTravel::Climbing)d.runningLaunch=false;
        bool wasPreparing=d.PreparingLaunch();
        d.travelTime=std::max(0.f,d.travelTime-dt);
        bool runLaunch=ridden&&riderInput.fast&&riderInput.forward>.5f&&player.pitch>.16f&&std::hypot(d.vx,d.vz)>speeds.run*.80f;
        auto quarry=controlled?commandTarget(*this,d.quarry,d.quarryId):DragonSight{};
        bool ownerHigh=follow&&player.y>d.y+6;
        bool chaseInAir=quarry.enemy&&quarry.y>d.y+d.BodyHeight()+2;
        bool launch=ridden?(riderInput.launch||runLaunch):controlled?(chaseInAir||(follow&&(ownerDistance>16||ownerHigh))):d.travelTime==0;
        if(d.travel==DragonTravel::Ground&&DragonBreeds[d.breed].flies&&d.age>=12&&launch){
            int bx=int(std::floor(d.x)),by=int(std::floor(d.y-.01f)),bz=int(std::floor(d.z));
            auto support=BodyMaterial(bx,by,bz);
            bool standing=IsSolid(support)&&std::abs(by+BlockSurface(support,d.x-bx,d.z-bz)-d.y)<.06f;
            if(standing&&PlayerMotion::ClearBody(*this,d.x,d.y+1,d.z,d.BodyRadius(),d.BodyHeight())){
                d.travel=DragonTravel::Climbing;d.travelTime=Dragon::ClimbTime+.80f*d.BeatPeriod();
                d.runningLaunch=std::hypot(d.vx,d.vz)>.50f*speeds.run;
                if(!d.runningLaunch)d.vx=d.vz=0;
                d.contactTime=0;
                d.vy=0;d.wing=tau*.5f;d.landingY=d.y;d.legTime=0;d.cruiseHeight=0;d.groundPause=0;
            }else d.travelTime=5;
        }
        if(d.travel==DragonTravel::Climbing&&d.travelTime==0){
            d.travel=DragonTravel::Cruising;d.travelTime=65+float(Hash(int(d.id),int(d.routeStep),314159)%24);
        }
        const bool escort=follow&&!quarry.enemy;
        const float spacing=3.5f+d.BodyRadius();
        const bool nearOwner=escort&&ownerDistance<8.f;
        const bool ownerSupported=nearOwner&&!PlayerMotion::ClearBody(*this,player.x,player.y-.24f,player.z,PlayerMotion::BodyRadius,.24f);
        auto nearLanding=[&](float x,float y,float z){
            return std::hypot(x-player.x,z-player.z)<8.f&&std::abs(y-player.y)<=2.25f;
        };
        if(escort&&d.travel==DragonTravel::Approaching&&
           (!ownerSupported||!nearLanding(d.landingX,d.landingY,d.landingZ))){
            d.travel=DragonTravel::Cruising;d.travelTime=30;
        }
        auto landingSite=[&](float wx,float wz){
            int x=int(std::floor(wx)),z=int(std::floor(wz));
            if(!Explored(x,z))return false;
            auto acceptFloor=[&](Block surface,float y){
                if(!IsSolid(surface)||IsCanopy(surface)||TreePart(surface)||IsTrunk(surface)||y+2*size>=TopY())return false;
                if(!PlayerMotion::ClearBody(*this,x+.5f,y,z+.5f,d.BodyRadius(),d.BodyHeight()))return false;
                d.landingX=x+.5f;d.landingY=y;d.landingZ=z+.5f;return true;
            };
            if(escort){
                if(std::hypot(x+.5f-player.x,z+.5f-player.z)<d.BodyRadius()+.65f)return false;
                // Prefer the supporting floor before considering adjacent levels or an overhead ledge.
                int floor=int(std::floor(player.y-.01f));
                for(int offset:{0,1,-1,2,-2,3}){
                    int by=floor+offset;
                    Block surface=Get(x,by,z);
                    float y=by+BlockSurface(surface,.5f,.5f);
                    if(nearLanding(x+.5f,y,z+.5f)&&acceptFloor(surface,y))return true;
                }
                return false;
            }
            Block surface;
            float y=RainSurface(x,z,surface);
            if(IsStair(surface))y=std::ceil(y)-1.f+BlockSurface(surface,.5f,.5f);
            return acceptFloor(surface,y);
        };
        const bool shiftForLift=riderInput.descend&&!d.shiftHeld&&d.flare.angle>.25f;
        if(ridden&&(riderInput.ascend||shiftForLift)&&d.travel==DragonTravel::Approaching){
            d.travel=DragonTravel::Cruising;d.travelTime=30;
        }
        const bool nearTouchdown=!commandedDive(riderInput,player.pitch)&&player.pitch<.10f&&d.vy<-.65f&&d.vy> -5.5f&&
            d.y-d.groundY<std::clamp(-.85f*d.vy,.60f,2.2f)*size;
        bool requestLanding=ridden?(riderInput.descend||nearTouchdown)&&!riderInput.ascend&&!shiftForLift&&!d.shiftConsumed&&
            !d.liftingStroke&&d.y<d.groundY+6&&d.vy> -9&&std::hypot(d.vx,d.vz)<12:
            controlled?(follow?ownerSupported&&d.survey<=dt:d.order!=DragonOrder::Attack):d.travelTime==0;
        if(d.travel==DragonTravel::Cruising&&requestLanding){
            float lead=ridden?std::min(12.f,1.25f*std::hypot(d.vx,d.vz)):controlled?0.f:std::clamp((d.y-d.groundY)*.74f,8.f,40.f);
            float alongX=-std::sin(d.yaw),alongZ=-std::cos(d.yaw);
            bool found=false;
            if(escort){
                float bearing=std::atan2(d.z-player.z,d.x-player.x);
                for(int i=0;i<12&&!found;++i){
                    float a=bearing+i*2.40f;
                    float radius=spacing+float((i+1)%3-1);
                    found=landingSite(player.x+radius*std::cos(a),player.z+radius*std::sin(a));
                }
            }else{
                found=landingSite(d.x+alongX*lead,d.z+alongZ*lead);
                for(int i=0;i<12&&!found;++i){
                    float angle=i*2.4f+d.yaw,r=2.f+i;
                    found=landingSite(d.x+r*std::cos(angle),d.z+r*std::sin(angle));
                }
            }
            if(found){d.travel=DragonTravel::Approaching;d.travelTime=std::min(120.f,15+std::max(0.f,d.y-d.landingY)*.36f);}
            else d.travelTime=3;
        }
        bool flying=d.travel!=DragonTravel::Ground&&!d.PreparingLaunch();
        if(!controlled&&!ridden&&!d.PreparingLaunch()&&d.travel!=DragonTravel::Approaching&&d.groundPause<=0&&
           (d.legTime<=0||std::hypot(d.waypointX-d.x,d.waypointZ-d.z)<(flying?8.f:.65f)))
            chooseWaypoint(*this,d,flying);
        float tx=d.waypointX,tz=d.waypointZ;
        auto sight=ridden||controlled&&d.order==DragonOrder::Sleep?DragonSight{}:
            controlled&&quarry.enemy?quarry:DragonVision(d,d.gaze,dt,eyes);
        if(controlled&&!quarry.enemy)sight.enemy=false;
        if(controlled&&!sight.enemy){
            d.quarry=DragonFocus::None;
            if(d.order==DragonOrder::Attack)d.order=DragonOrder::Follow;
            bool approach=d.order==DragonOrder::Follow||d.order==DragonOrder::Guard;
            tx=approach?player.x:d.homeX;tz=approach?player.z:d.homeZ;
            d.resting=d.order==DragonOrder::Sleep?DragonMotion::Sleep:d.order==DragonOrder::Sit?DragonMotion::Sit:DragonMotion::Idle;
        }
        const auto temper=DragonBreeds[d.breed].temper;
        bool retreat=sight.enemy&&sight.kind==DragonFocus::Player&&temper==DragonTemper::Wary;
        bool pursue=sight.enemy&&!retreat;
        if(d.travel==DragonTravel::Approaching){tx=d.landingX;tz=d.landingZ;}
        else if(sight.enemy){
            tx=retreat?2*d.x-sight.x:sight.x;tz=retreat?2*d.z-sight.z:sight.z;
        }
        bool strafing=pursue&&d.breed==NightFury&&d.travel==DragonTravel::Cruising&&d.age>=12;
        if(strafing&&d.breathCooldown<=0&&d.chargeTime==0&&sight.y<d.y+size&&
           std::abs(std::remainder(std::atan2(d.x-sight.x,d.z-sight.z)-d.yaw,tau))<.6f){
            d.heavyBlast=(Hash(int(d.id),int(d.age*4),uint32_t(recipe.seed))%3)==0;
            float range=std::hypot(std::hypot(d.x-sight.x,d.z-sight.z),d.y-sight.y);
            d.heldCharge=0;d.plannedCharge=d.tamed?std::clamp(Dragon::PlasmaWindup+range*(d.heavyBlast?.28f:.12f),Dragon::PlasmaWindup,Dragon::MaxPlasmaHold):0.f;
            d.chargeTime=d.tamed?d.plannedCharge:Dragon::PlasmaWindup;
            d.gesture=DragonGesture::Breath;d.gestureTime=0;
        }
        if(d.chargingStaff&&(!ridden||riderInput.menuOpen||player.belt[player.selected].type!=DragonStaff)){
            d.chargingStaff=false;d.heldCharge=0;d.chargeTime=0;
        }
        if(d.chargeTime>0){
            if(!strafing&&!ridden){d.chargeTime=d.plannedCharge=d.heldCharge=0;d.breathCooldown=1;}
            else{
                if(ridden){
                    const float distance=60.f*std::cos(player.pitch);
                    d.breathTarget={player.x+distance*std::sin(player.yaw),player.y+player.Eye()+60.f*std::sin(player.pitch),player.z-distance*std::cos(player.yaw)};
                }else d.breathTarget={sight.x,sight.y-.55f,sight.z};
                if(d.chargingStaff){
                    d.heldCharge=std::min(Dragon::MaxPlasmaHold,d.heldCharge+dt);
                    d.chargeTime=std::max(riderInput.abilityHeld?.001f:0.f,Dragon::PlasmaWindup-d.heldCharge);
                }else{
                    d.chargeTime=std::max(0.f,d.chargeTime-dt);
                    if(d.plannedCharge>0)d.heldCharge=d.plannedCharge-d.chargeTime;
                }
                if(d.chargeTime==0){
                    float sx=d.x-std::sin(d.yaw)*2.2f*size,sy=d.y+1.15f*size,sz=d.z-std::cos(d.yaw)*2.2f*size;
                    if(ridden&&riddenMuzzle){sx=(*riddenMuzzle)[0];sy=(*riddenMuzzle)[1];sz=(*riddenMuzzle)[2];}
                    float dx=d.breathTarget[0]-sx,dy=d.breathTarget[1]-sy,dz=d.breathTarget[2]-sz;
                    float power=d.chargingStaff||d.plannedCharge>0?std::clamp((d.heldCharge-Dragon::PlasmaWindup)/(Dragon::MaxPlasmaHold-Dragon::PlasmaWindup),0.f,1.f):0.f;
                    if(d.chargingStaff||d.plannedCharge>0)d.heavyBlast=false;
                    float speed=(d.heavyBlast?19.f:28.f+7.f*power)/std::max(.1f,std::hypot(std::hypot(dx,dz),dy));
                    if(plasmaBolts.size()<96&&ClearDropPath({d.x,d.y+size,d.z},{sx,sy,sz})){
                        plasmaBolts.push_back({{sx,sy,sz},{dx*speed,dy*speed,dz*speed},{sx,sy,sz},2.7f,d.heavyBlast,d.id,power});
                        d.crestAfterglow=1.f;
                        if(d.chargingStaff&&recipe.mode!=Mode::Creative)player.belt[player.selected].Wear();
                    }
                    d.breathCooldown=d.heavyBlast?6.f:3.4f+2.6f*power;
                    d.chargingStaff=false;d.heldCharge=d.plannedCharge=0;
                }
            }
        }
        if(!controlled&&!ridden&&d.travel==DragonTravel::Cruising){
            d.nextHover-=dt;
            if(d.nextHover<=0&&d.y>d.groundY+8){
                d.hoverTime=2.8f+fraction(Hash(int(d.id),int(d.age),48))*3;
                d.hoverHeight=d.y;d.nextHover=16+float(Hash(int(d.id),int(d.age),54)%14);
            }
            d.hoverTime=std::max(0.f,d.hoverTime-dt);
        }else d.hoverTime=0;
        bool escortHover=escort&&ownerDistance<spacing+1.f;
        bool hovering=d.travel==DragonTravel::Cruising&&(strafing||escortHover||d.hoverTime>0);
        if(controlled&&d.travel==DragonTravel::Ground&&std::hypot(tx-d.x,tz-d.z)>3){
            float bearing=std::atan2(d.x-tx,d.z-tz),probe=1.2f+d.BodyRadius();
            auto clear=[&](float a){
                float x=d.x-std::sin(a)*probe,z=d.z-std::cos(a)*probe;
                return PlayerMotion::ClearBody(*this,x,d.y+.96f,z,d.BodyRadius(),d.BodyHeight());
            };
            if(!clear(bearing))for(float offset:{.65f,-.65f,1.15f,-1.15f,1.58f,-1.58f}){
                float a=bearing+offset*((d.id&1)?1.f:-1.f);
                if(clear(a)){tx=d.x-std::sin(a)*4;tz=d.z-std::cos(a)*4;break;}
            }
        }
        const float dxTarget=tx-d.x,dzTarget=tz-d.z;
        const float targetRange=std::hypot(dxTarget,dzTarget);
        float turn=std::remainder(std::atan2(-dxTarget,-dzTarget)-d.yaw,tau);
        float horizontal=std::hypot(d.vx,d.vz);
        bool walking=d.settle<=0&&(sight.enemy||d.groundPause<=0);
        if(controlled)walking=sight.enemy||((d.order==DragonOrder::Follow||d.order==DragonOrder::Guard)&&ownerDistance>spacing);
        bool turning=(!hovering||strafing)&&(flying||walking)&&std::hypot(tx-d.x,tz-d.z)>.35f*size;
        auto aim=[&](DragonGaze& gaze,const DragonSight& target,float restYaw,float eyeOffset){
            float yaw=restYaw,pitch=ridden?player.pitch-d.pitch:0;
            if(target.kind!=DragonFocus::None){
                float dx=target.x-d.x-eyeOffset*std::cos(d.yaw),dz=target.z-d.z+eyeOffset*std::sin(d.yaw);
                yaw=std::remainder(std::atan2(-dx,-dz)-d.yaw,tau);
                pitch=std::atan2(target.y-d.y-1.05f*size,std::max(.1f,std::hypot(dx,dz)))-d.pitch;
            }
            gaze.lookYaw.Track(std::clamp(yaw,-1.04f,1.04f),12,dt);
            gaze.lookPitch.Track(std::clamp(pitch,-.56f,.66f),11,dt);
            gaze.neckYaw.Track(gaze.lookYaw.angle,6,dt);gaze.neckPitch.Track(gaze.lookPitch.angle,6,dt);
            return yaw;
        };
        const bool canRoll=ridden&&d.travel==DragonTravel::Cruising&&d.y>d.groundY+4;
        if(ridden){
            float heading=-player.yaw;
            if(d.travel==DragonTravel::Ground&&std::abs(riderInput.side)>.02f)
                heading-=std::atan2(riderInput.side,std::abs(riderInput.forward));
            turn=std::remainder(heading-d.yaw,tau);
            // A/D controls only the axial roll. The rider can still steer with the view.
            turning=true;
            walking=std::abs(riderInput.forward)+std::abs(riderInput.side)>.02f;
        }
        float navigation=turning?turn:0;
        bool twin=d.breed==Zippleback;
        float desiredLook=aim(d.gaze,sight,navigation-(twin?.14f:0.f),twin?.44f*size:0.f);
        if(twin){
            auto other=ridden||(controlled&&d.order==DragonOrder::Sleep)?DragonSight{}:DragonVision(d,d.rightGaze,dt,eyes,&sight);
            aim(d.rightGaze,other,navigation+.18f,-.44f*size);
        }
        d.lookRoll.Track(flying&&turning?std::clamp(turn*.48f,-.28f,.28f):0,10,dt);
        if(ridden&&d.travel==DragonTravel::Ground)
            d.steering={std::clamp(3.f*turn,-2.6f,2.6f),0};
        else d.steering.Track(turning?std::clamp(turn*1.65f,-1.25f,1.25f):0,3.5f,dt);
        float turnRate=d.steering.angle;
        d.yaw=std::remainder(d.yaw+turnRate*dt,tau);
        float bankTarget=flying?std::clamp(std::atan2(horizontal*turnRate,9.81f),-.76f,.76f):0;
        // Releasing the ailerons levels the dragon. Account for its remaining angular
        // momentum when choosing which way to recover near the inverted position.
        float aileron=canRoll?riderInput.side:0.f;
        float stoppingAngle=std::remainder(d.riderRoll+.14f*d.riderRollRate,tau);
        float commanded=std::abs(aileron)>.08f?-2.55f*aileron:std::clamp(-4.f*stoppingAngle,-2.55f,2.55f);
        float previousRoll=d.riderRoll;
        float previousRate=d.riderRollRate;
        d.riderRollRate=ease(previousRate,commanded,8.f,dt);
        d.riderRoll=std::remainder(d.riderRoll+.5f*(previousRate+d.riderRollRate)*dt,tau);
        d.roll.Track(bankTarget,4.f,dt);
        d.bank=std::remainder(d.roll.angle+d.riderRoll,tau);
        d.wingRoll.Step(canRoll?std::remainder(d.riderRoll-previousRoll,tau):0.f,dt,d.bank,d.pitch);
        const float space=atmosphere::spaceFraction(d.y);
        const auto initial=std::array{d.vx,d.vy,d.vz};
        float velocityY=d.vy;
        if(!strafing&&pursue&&d.bite<=0&&std::abs(desiredLook)<.85f&&
           std::hypot(std::hypot(sight.x-d.x,sight.z-d.z),sight.y-d.y-size)<1.25f+1.15f*size&&
           ClearDropPath({d.x,d.y+1.05f*size,d.z},{sight.x,sight.y,sight.z})){
            if(sight.kind==DragonFocus::Goblin){
                auto hit=std::find_if(goblins.begin(),goblins.end(),[&](const Goblin& g){return g.id==sight.id;});
                if(hit!=goblins.end()){
                    DamageMob(hit->health,StoneAxe,hit->x,hit->y+Goblin::Eye,hit->z,false);
                    FinishGoblinHit(hit,d.x,d.y,d.z);
                }
            }else if(sight.kind==DragonFocus::Player){
                int before=player.health;player.Hit(temper==DragonTemper::Territorial?9:6,Traveler::Cause::Dragon);
                if(player.health<before)DefendOwner(DragonFocus::Dragon,d.id);
            }else if(sight.kind==DragonFocus::Dragon){
                for(auto& other:dragons)if(other.id==sight.id)DamageMob(other.health,StoneAxe,sight.x,sight.y,sight.z,false);
            }else if(sight.kind==DragonFocus::Animal){
                auto it=animals.find(int(sight.id));
                if(it!=animals.end())DamageMob(it->second.health,StoneAxe,sight.x,sight.y,sight.z,false);
            }
            d.gesture=DragonGesture::Bite;d.gestureTime=0;
            d.bite=temper==DragonTemper::Territorial?1.05f:1.55f;
        }
        float fx=-std::sin(d.yaw),fz=-std::cos(d.yaw);
        if((d.survey-=dt)<=0){
            d.survey=.28f;Block floor;
            int x=int(std::floor(d.x)),z=int(std::floor(d.z));
            if(controlled||Explored(x,z)){
                d.groundY=RainSurface(x,z,floor);
                const bool indoors=d.groundY>d.y+d.BodyHeight();
                if(indoors||IsCanopy(floor)){
                    int y=indoors?int(std::floor(d.y)):int(std::ceil(d.groundY))-1;
                    while(y>FloorY()&&!IsSolid(BodyMaterial(x,y,z))&&!Water(x,y,z)&&!Lava({x,y,z}))--y;
                    d.groundY=y+std::max({BlockSurface(BodyMaterial(x,y,z),.5f,.5f),WaterHeight(x,y,z),LavaHeight({x,y,z})});
                }
            }
        }
        DragonMotion motion=DragonMotion::Idle;
        auto advancePhase=[&](float advance){
            float old=d.wing;
            d.wing=std::fmod(old+advance,tau);
            if(old<tau*.30f?old+advance>=tau*.30f:old+advance>=tau*1.30f){
                if(wakes.size()<128)wakes.push_back({d.x,d.y+.15f*size,d.z,1.8f+size*2,4+size*2,0});
                if(std::hypot(d.x-player.x,d.z-player.z)<34)dragonSounds.push_back({d.breed,DragonCall::Flap,unsigned(d.id+int(clock)),d.x,d.y,d.z});
            }
        };
        auto advanceWing=[&](float effort){advancePhase(tau*dt*effort/d.BeatPeriod());};
        // Steer the body first. Thrust toward the destination is zero while it is
        // behind the dragon, and tapers near the owner so it can settle alongside.
        float escortX=0,escortZ=0,closing=0;
        if(escort&&targetRange>.001f){
            escortX=dxTarget/targetRange;escortZ=dzTarget/targetRange;
            closing=std::clamp(escortX*fx+escortZ*fz,0.f,1.f);
        }
        if(space==1.f&&flying){
            motion=DragonMotion::Glide;
            d.holdingAltitude=false;
            if(ridden)d.pitch=ease(d.pitch,player.pitch,1.1f,dt);
        }else if(d.travel==DragonTravel::Approaching){
            float dx=tx-d.x,dz=tz-d.z,dist=std::hypot(dx,dz);
            float above=std::max(0.f,d.y-d.landingY);
            float rate=std::min({2.2f,speeds.flight/std::max(.01f,dist),6.f/std::max(2.f,above)});
            // Flare along the remaining approach velocity once over usable ground.
            // A vertical approach still comes to rest directly over its landing site.
            const float plane=d.landingY;
            const bool finalApproach=above<2.8f*size&&dist<4.f*size&&
                std::abs(d.groundY-plane)<.15f&&std::hypot(d.vx,d.vz)>.35f&&
                (!escort||nearLanding(d.x,plane,d.z)&&ownerDistance>spacing);
            if(finalApproach){
                d.vx*=std::exp(-.55f*dt);d.vz*=std::exp(-.55f*dt);
            }else{
                d.vx=ease(d.vx,dx*rate,3.f,dt);d.vz=ease(d.vz,dz*rate,3.f,dt);
            }
            float clearance=std::min(above,dist*.48f);
            float descent=finalApproach?-std::sqrt(2.4f*size*above):(clearance-above)*1.7f;
            if(dist<.12f&&above>0)descent=std::min(descent,-std::sqrt(.85f*size*above));
            d.vy=ease(d.vy,std::clamp(descent,-7.5f,3.f),4.f,dt);
            d.pitch=ease(d.pitch,std::lerp(dist>1?-.13f:0.f,.23f,d.flare.angle),4,dt);
            d.flex=ease(d.flex,0,3,dt);motion=above>9?DragonMotion::Glide:DragonMotion::Land;
            if(motion==DragonMotion::Land)advanceWing(1.f);
            d.vy=std::max({d.vy,-above/dt,-std::sqrt(2.4f*size*above)});
            if((finalApproach||dist<.12f)&&d.y+d.vy*dt<=plane+.0001f&&landingSite(d.x,d.z)&&std::abs(d.y+d.vy*dt-d.landingY)<.01f){
                d.y=d.groundY=d.landingY;d.homeX=d.x;d.homeZ=d.z;
                d.travel=DragonTravel::Ground;d.travelTime=13+d.id%11;
                d.vy=0;d.contactTime=.75f;d.settle=1.0f;d.groundPause=0;d.legTime=0;d.resting=DragonMotion::Idle;flying=false;
                motion=std::hypot(d.vx,d.vz)>.30f?DragonMotion::Walk:DragonMotion::Idle;
            }else if(d.travelTime==0){d.travel=DragonTravel::Cruising;d.travelTime=3;}
        }else if(d.travel==DragonTravel::Climbing){
            motion=DragonMotion::Takeoff;
            if(d.PreparingLaunch()){
                d.wing=tau*std::fmod(1.30f-(d.travelTime-Dragon::ClimbTime)/d.BeatPeriod(),1.f);
                if(d.runningLaunch){
                    d.vx=ease(d.vx,fx*speeds.run,3.f,dt);d.vz=ease(d.vz,fz*speeds.run,3.f,dt);
                }
                d.pitch=ease(d.pitch,0,6,dt);
                d.vy=0;
            }else{
                advanceWing(1.f);
                float elapsed=Dragon::ClimbTime-d.travelTime;
                float drive=std::clamp(elapsed/(.65f*std::sqrt(size)),0.f,1.f);
                drive*=drive*(3-2*drive);
                float active=wasPreparing?std::min(dt,elapsed):dt;
                float beat=std::max(0.f,std::sin(d.wing));
                float climb=(ridden?2.8f+2.8f*std::max(0.f,std::sin(player.pitch)):3.55f)*std::sqrt(size);
                float forward=speeds.flight*std::lerp(.40f,.87f,d.flightBoost.angle);
                d.vy+=active*(6.f*(climb*drive-d.vy)+drive*(3.3f*beat-1.f));
                d.vx=ease(d.vx,(escort?escortX*closing:fx)*forward,drive*4,active);
                d.vz=ease(d.vz,(escort?escortZ*closing:fz)*forward,drive*4,active);
                d.pitch=ease(d.pitch,.20f*drive,3.f,active);
            }
        }else if(ridden&&flying){
            motion=flyMounted(d,riderInput,player.pitch,speeds.flight,AirVelocity(d.x,d.y,d.z),dt,advancePhase);
        }else if(flying){
            float altitude=d.groundY+d.cruiseHeight*std::lerp(.7f,1.f,size);
            if(follow)altitude=std::max(d.groundY+3.f,player.y+std::clamp(ownerDistance*.18f,3.f,18.f));
            if(d.hoverTime>0)altitude=d.hoverHeight;
            if(pursue)altitude=strafing?std::max(d.groundY+5,sight.y+7):std::max(d.groundY+1,sight.y-size*.45f);
            float error=altitude-d.y;
            auto air=AirVelocity(d.x,d.y,d.z);
            float forward=std::hypot(d.vx-air[0],d.vz-air[2]);
            bool climbing=error>(d.motion==DragonMotion::Climb?10.f:16.f);
            bool diving=error<(d.motion==DragonMotion::Dive?-7.f:-12.f);
            bool powered=hovering||climbing||error>(d.motion==DragonMotion::Flap?1.5f:5.f);
            motion=hovering?DragonMotion::Hover:diving?DragonMotion::Dive:climbing?DragonMotion::Climb:powered?DragonMotion::Flap:DragonMotion::Glide;
            float effort=std::clamp(.82f+error*.045f+(pursue?.24f:0)+.16f*std::sin(clock*.47f),.48f,1.42f);
            d.wingPower=ease(d.wingPower,effort,2.8f,dt);
            if(powered)advanceWing(d.wingPower);
            float beat=powered?d.wingPower*(.5f-.5f*std::cos(d.wing)):0;
            float lift=std::min(9.f,forward*forward*.105f)*(motion==DragonMotion::Dive?.35f:1.f);
            float ay=lift-9.81f+beat*13.f+std::clamp(error*1.3f,-9.f,14.f)+(air[1]-d.vy)*1.6f;
            d.vy=std::clamp(d.vy+ay*dt,-15.f,9.f);
            float descentGain=std::max(0.f,-d.vy)*(diving?1.08f:.48f);
            if(hovering)d.vy=ease(velocityY,std::clamp(error*1.45f,-4.f,5.f),3.5f,dt);
            float speed=speeds.flight*(1.f+std::sin(clock*.28f)*.10f+(pursue?.13f:0.f)+beat*.24f)+descentGain;
            speed*=1.f-.35f*std::min(std::abs(turn),1.f);
            if(hovering)speed=strafing?std::clamp(std::hypot(sight.x-d.x,sight.z-d.z)-8.f,-2.f,2.f):0;
            if(escort){
                speed=std::min(speed,1.6f*std::max(0.f,ownerDistance-spacing))*closing;
                d.vx=ease(d.vx,escortX*speed,2.8f,dt);
                d.vz=ease(d.vz,escortZ*speed,2.8f,dt);
            }else{
                d.vx=ease(d.vx,fx*speed+(hovering?0:air[0]*.55f),hovering?2.8f:1.2f,dt);
                d.vz=ease(d.vz,fz*speed+(hovering?0:air[2]*.55f),hovering?2.8f:1.2f,dt);
            }
            d.pitch=ease(d.pitch,std::atan2(d.vy,std::max(3.f,forward)),3,dt);
            float pressure=std::clamp(beat*.85f+forward*.017f-air[1]*.035f+(air[0]*fz-air[2]*fx)*.045f*std::sin(clock*3.2f),-1.f,1.f);
            d.flexVelocity+=((pressure-d.flex)*44.f-d.flexVelocity*7.f)*dt;
            d.flex=std::clamp(d.flex+d.flexVelocity*dt,-1.f,1.f);
        }else{
            if(d.weights[int(DragonMotion::Land)]>.0001f)
                d.wing=std::fmod(d.wing+tau*dt*d.weights[int(DragonMotion::Land)]/d.BeatPeriod(),tau);
            d.pitch=ease(d.pitch,0,4,dt);
            float speed=walking?(sight.enemy?speeds.run:speeds.walk):0;
            float forward=ridden?riderInput.forward:1,side=ridden?riderInput.side:0;
            float travelX=fx,travelZ=fz;
            if(ridden){
                speed=riderInput.fast?speeds.run:speeds.walk;
                float length=std::max(1.f,std::hypot(forward,side));
                forward/=length;side/=length;
                travelX=std::sin(player.yaw);travelZ=-std::cos(player.yaw);
            }
            float walkX=escort?escortX*closing:travelX*forward-travelZ*side;
            float walkZ=escort?escortZ*closing:travelZ*forward+travelX*side;
            const float grip=std::lerp(4.f,1.15f,d.contactTime/.75f);
            d.vx=ease(d.vx,walkX*speed,grip,dt);d.vz=ease(d.vz,walkZ*speed,grip,dt);
            float groundSpeed=std::hypot(d.vx,d.vz);
            motion=groundSpeed>.30f?(groundSpeed>.74f*speeds.run?DragonMotion::Run:DragonMotion::Walk):(ridden?DragonMotion::Idle:d.resting);
            d.vy=std::max(-8.f,d.vy-9.81f*dt);
        }
        if(space>0){
            float forward=0,up=0,headingX=fx,headingZ=fz;
            if(ridden){
                forward=std::max(0.f,riderInput.forward)*std::cos(player.pitch);
                up=std::clamp(std::max(0.f,riderInput.forward)*std::sin(player.pitch)+int(riderInput.ascend)-int(riderInput.descend),-1.f,1.f);
            }else if(follow){
                const float distance=std::max(1.f,std::hypot(ownerDistance,player.y-d.y));
                forward=std::min(1.f,ownerDistance/distance);
                if(ownerDistance>1.f){headingX=(player.x-d.x)/ownerDistance;headingZ=(player.z-d.z)/ownerDistance;}
                up=(player.y-d.y)/distance;
            }
            const float brake=ridden&&(riderInput.brake||riderInput.forward<-.1f)?std::exp(-.18f*dt):1.f;
            const float speed=speeds.flight*(ridden&&riderInput.fast?1.8f:1.f);
            auto steer=[&](float air,float old,float input){
                return std::lerp(air,brake*atmosphere::drift(old,input,speed,1.5f,dt),space);
            };
            d.vx=steer(d.vx,initial[0],headingX*forward);
            const float pull=atmosphere::gravityFraction(d.y)-(1.f-space);
            const float lift=flying?std::max(0.f,up):0.f;
            d.vy=steer(d.vy,initial[1],up)-9.81f*pull*(1.f-lift)*dt;
            d.vz=steer(d.vz,initial[2],headingZ*forward);
        }
        float verticalLoad=std::clamp((d.vy-velocityY)/dt,-14.f,14.f);
        d.legDrag.Track(flying?std::clamp(horizontal*.032f+verticalLoad*.013f,0.f,.52f):0,4.f,dt);
        d.wingLoad.Track(flying?std::clamp(d.flex*.50f+verticalLoad*.025f,-.48f,.53f):0,6.f,dt);
        float nx=d.x+d.vx*dt,nz=d.z+d.vz*dt;
        float ny=std::max(d.y+d.vy*dt,float(FloorY()));
        if(flying&&d.travel!=DragonTravel::Approaching&&(!ridden||d.travel!=DragonTravel::Cruising)&&(d.travel!=DragonTravel::Climbing||d.groundY>d.landingY+.05f))
            ny=std::max(ny,std::min(d.y+6*dt,d.groundY+.05f));
        else if(!flying){
            int bx=int(std::floor(nx)),bz=int(std::floor(nz)),by=int(std::floor(d.y+.6f));
            float support=float(FloorY());
            for(int y=by;y>=std::max(FloorY(),int(std::floor(ny))-2);--y){
                auto b=BodyMaterial(bx,y,bz);
                if(IsSolid(b)){support=y+BlockSurface(b,nx-bx,nz-bz);break;}
            }
            if(support<=d.y+.61f&&ny<=support){ny=support;d.vy=0;}
        }
        if(!controlled&&!Explored(int(std::floor(nx)),int(std::floor(nz)))){
            nx=d.x;nz=d.z;d.legTime=0;d.vx=d.vz=0;
        }
        auto fits=[&](float x,float y,float z){
            if(PlayerMotion::ClearBody(*this,x,y,z,d.BodyRadius(),d.BodyHeight()))return true;
            if(!bodyFits||y<FloorY()+1||!atmosphere::validAltitude(y)||!Inside(int(std::floor(x)),Bottom,int(std::floor(z))))return false;
            return bodyFits(d,x,y,z);
        };
        if(ridden&&d.travel==DragonTravel::Cruising){
            // Sweep the entire step so even a thin ledge or a single-block wall stops a fast dive.
            float ox=d.x,oy=d.y,oz=d.z;
            int steps=std::max(1,int(std::ceil(std::hypot(std::hypot(nx-ox,nz-oz),ny-oy)/.22f)));
            for(int i=1;i<=steps;++i){
                float t=float(i)/steps,x=std::lerp(ox,nx,t),y=std::lerp(oy,ny,t),z=std::lerp(oz,nz,t);
                if(fits(x,y,z)){d.x=x;d.y=y;d.z=z;continue;}
                bool down=!fits(d.x,y,d.z);
                bool wall=!fits(x,d.y,z);
                float impact=down?std::abs(d.vy):0.f;
                if(wall||!down)impact=std::max(impact,std::hypot(d.vx,d.vz));
                int damage=int(std::ceil(std::max(0.f,impact-12.f)*1.25f));
                if(damage){
                    d.health=std::max(0,d.health-damage);
                    if(recipe.mode!=Mode::Creative)player.Hit((damage+1)/2,Traveler::Cause::Crash);
                    dragonSounds.push_back({d.breed,d.health?DragonCall::Hurt:DragonCall::Death,d.id,d.x,d.y,d.z});
                }
                if(down&&d.vy<0){
                    d.travel=DragonTravel::Ground;d.travelTime=10;d.groundY=d.y;
                    d.settle=.65f;d.resting=motion=DragonMotion::Idle;d.riderRoll=d.riderRollRate=0;
                    if(!wall&&!damage){
                        d.vy=0;d.contactTime=.75f;
                        motion=std::hypot(d.vx,d.vz)>.30f?DragonMotion::Walk:DragonMotion::Idle;
                        break;
                    }
                }
                d.vx=d.vy=d.vz=0;break;
            }
        }else{
            float walkY=d.y;
            if(!flying&&!fits(nx,walkY,nz)&&std::hypot(d.vx,d.vz)>.1f){
                // A full step is possible only with clearance for the entire torso above it.
                for(float step:{.5f,1.f})if(fits(d.x,d.y+step,d.z)&&fits(nx,d.y+step,nz)){
                    walkY+=step;ny=walkY;break;
                }
            }
            if(fits(nx,walkY,nz)){d.x=nx;d.z=nz;}
            else{
                if(fits(nx,walkY,d.z))d.x=nx;else d.vx=0;
                if(fits(d.x,walkY,nz))d.z=nz;else d.vz=0;
            }
            d.y=walkY;
            if(fits(d.x,ny,d.z))d.y=ny;
            else{
                float safe=walkY,blocked=ny;
                for(int k=0;k<7;++k){float mid=(safe+blocked)*.5f;if(fits(d.x,mid,d.z))safe=mid;else blocked=mid;}
                d.y=safe;d.vy=0;
            }
        }
        if(d.travel==DragonTravel::Ground){
            float reach=std::max(.35f,d.BodyRadius());
            auto footbed=[&](float dx,float dz){
                float x=d.x+dx,z=d.z+dz;int bx=int(std::floor(x)),bz=int(std::floor(z));
                for(int y=int(std::floor(d.y+.48f));y>=int(std::floor(d.y))-2;--y){
                    auto b=BodyMaterial(bx,y,bz);if(IsSolid(b))return std::clamp(y+BlockSurface(b,x-bx,z-bz),d.y-1.f,d.y+.6f);
                }
                return d.y-1.f;
            };
            float fore=footbed(fx*reach,fz*reach),aft=footbed(-fx*reach,-fz*reach);
            float right=footbed(-fz*reach,fx*reach),left=footbed(fz*reach,-fx*reach);
            d.pitch=ease(d.pitch,std::clamp(std::atan2(fore-aft,2*reach),-.42f,.42f),9,dt);
            d.bank=ease(d.bank,std::clamp(std::atan2(right-left,2*reach),-.35f,.35f),9,dt);
            d.roll.angle=d.bank;
        }
        d.shiftHeld=ridden&&riderInput.descend;
        if(ridden){player.x=d.x;player.y=d.y+.9f*size;player.z=d.z;}
        d.Animate(motion,dt);
        if((d.callIn-=dt)<=0){
            if(!flying&&d.gesture==DragonGesture::None){d.gesture=DragonGesture::Call;d.gestureTime=0;}
            d.callIn=9+(d.id+int(clock))%12;
            dragonSounds.push_back({d.breed,DragonCall::Growl,unsigned(d.id+int(clock)),d.x,d.y,d.z});
        }
    }
    std::erase_if(dragons,[&](const Dragon& d){if(d.health>0)return false;FinishDragonDeath(d);return true;});
    ResolveDragonContacts();
    if(!wakes.empty())for(auto& drop:drops){
        float pushX=0,pushZ=0;
        for(const auto& wake:wakes){
            float dx=drop.x-wake.x,dz=drop.z-wake.z,dy=drop.y-wake.y;
            float weight=1-(dx*dx+dy*dy+dz*dz)/(wake.radius*wake.radius);
            if(weight>0){pushX+=dx*weight*wake.strength;pushZ+=dz*weight*wake.strength;}
        }
        drop.vx+=dt*pushX;drop.vz+=dt*pushZ;
    }
}
bool VoxelWorld::StrikeDragon(uint32_t id,Block tool){
    auto it=std::find_if(dragons.begin(),dragons.end(),[&](const Dragon& d){return d.id==id;});
    if(it==dragons.end())return false;
    auto& d=*it;
    float dx=d.x-player.x,dy=d.y-player.y,dz=d.z-player.z;
    float reach=4+.95f*d.Size();
    if(dx*dx+dy*dy+dz*dz>reach*reach||!ClearDropPath({player.x,player.y+player.Eye(),player.z},{d.x,d.y+.85f*d.Size(),d.z}))return false;
    if(recipe.mode!=Mode::Creative){d.provoked=10.f;d.gaze.sense=0;}
    DamageMob(d.health,tool,d.x,d.y+1.1f*d.Size(),d.z,MeleeCritical());
    dragonSounds.push_back({d.breed,d.health?DragonCall::Hurt:DragonCall::Death,d.id+unsigned(d.health),d.x,d.y,d.z});
    if(!d.health){FinishDragonDeath(d);dragons.erase(it);}
    return true;
}
void VoxelWorld::FinishDragonDeath(const Dragon& d){
    int x=int(std::floor(d.x)),z=int(std::floor(d.z));
    int floor=int(std::floor(d.y-.001f));
    while(floor>FloorY()&&!IsSolid(Get(x,floor,z)))--floor;
    float height=std::max(0.f,d.y-floor);
    float fall=(std::max(0.f,d.vy)+std::sqrt(32.f*height))/16.f;
    dragonCorpses.push_back({d,0,GoblinCorpse::RestTime+fall*1.8f+height*.04f});
    experienceOrbs.push_back({d.x,d.y+.25f,d.z,1.5f,0,8});
    if(mountedDragon==d.id)mountedDragon=0;
}
void VoxelWorld::SaveDragons(std::ostream& out) const{
    out<<"dragonsV8 "<<nextDragon_<<' '<<dragonSites_.size()<<' '<<dragons.size()<<' '<<nests.size()<<' '<<mountedDragon<<'\n';
    for(auto [x,z]:dragonSites_)out<<x<<' '<<z<<'\n';
    for(const auto& d:dragons)out<<d.id<<' '<<d.breed<<' '<<d.coat<<' '<<d.x<<' '<<d.y<<' '<<d.z<<' '<<d.homeX<<' '<<d.homeZ<<' '<<d.vx<<' '<<d.vy<<' '<<d.vz<<' '<<d.yaw<<' '<<std::setprecision(17)<<d.age<<std::setprecision(9)<<' '<<d.health<<' '<<int(d.female)<<' '<<int(d.travel)<<' '<<d.travelTime<<' '<<d.landingX<<' '<<d.landingY<<' '<<d.landingZ<<' '<<d.waypointX<<' '<<d.waypointZ<<' '<<d.cruiseHeight<<' '<<d.routeStep<<' '<<d.legTime<<' '<<d.settle<<' '<<d.groundPause<<' '<<d.gaze.glanceIn<<' '<<int(d.resting)<<' '<<d.breedCooldown<<' '<<d.nextHover<<' '<<d.hoverTime<<' '<<d.hoverHeight<<' '<<d.breathCooldown<<' '<<d.tamed<<' '<<d.bank<<' '<<d.pitch<<' '<<d.trust<<' '<<d.feedCooldown<<' '<<d.provoked<<' '<<int(d.order)<<' '<<d.hunger<<' '<<int(d.quarry)<<' '<<d.quarryId<<' '<<d.returningToOwner<<'\n';
    for(const auto& n:nests)out<<n.kind<<' '<<n.x<<' '<<n.y<<' '<<n.z<<' '<<n.remaining<<'\n';
}
bool VoxelWorld::ReadDragons(std::istream& in,int version){
    size_t sites,live,eggs;
    if(!(in>>nextDragon_>>sites>>live>>eggs)||!nextDragon_||sites>4000000||live>populationLimit||eggs>populationLimit-live)return false;
    if(version>=5&&!(in>>mountedDragon))return false;
    for(size_t i=0;i<sites;++i){int x,z;if(!(in>>x>>z)||!dragonSites_.emplace(x,z).second)return false;}
    std::set<uint32_t> ids;
    for(size_t i=0;i<live;++i){
        Dragon d;
        if(!(in>>d.id>>d.breed>>d.coat>>d.x>>d.y>>d.z>>d.homeX>>d.homeZ>>d.vx>>d.vy>>d.vz>>d.yaw>>d.age>>d.health)||d.health<=0||d.health>Dragon::MaxHealth||
           !d.id||d.id>=nextDragon_||!ids.insert(d.id).second||d.breed<0||(d.breed>=DragonCount&&!RetiredDragonBreed(d.breed))||d.coat<0||d.coat>255||
           !validPosition(d.x,d.y,d.z)||!validPosition(d.homeX,d.y,d.homeZ)||!(std::abs(d.vx)+std::abs(d.vy)+std::abs(d.vz)<100)||
           !std::isfinite(d.yaw)||!(d.age>=0&&d.age<1e12))return false;
        if(version>=2){
            int sex,travel;
            if(!(in>>sex>>travel>>d.travelTime>>d.landingX>>d.landingY>>d.landingZ)||sex<0||sex>1||travel<0||travel>3||
               !(d.travelTime>=0&&d.travelTime<=120)||!validPosition(d.landingX,d.landingY,d.landingZ)||(travel!=0&&!RetiredDragonBreed(d.breed)&&!DragonBreeds[d.breed].flies))return false;
            d.female=sex!=0;d.travel=DragonTravel(travel);
        }else{
            d.female=(Hash(int(d.id),d.breed,uint32_t(recipe.seed))&1)!=0;
            if(!RetiredDragonBreed(d.breed)&&DragonBreeds[d.breed].flies&&d.age>=12&&(std::abs(d.vy)>.05f||std::hypot(d.vx,d.vz)>2))d.travel=DragonTravel::Cruising;
            d.travelTime=6+d.id%8;
        }
        if(version>=3){
            int rest;
            if(!(in>>d.waypointX>>d.waypointZ>>d.cruiseHeight>>d.routeStep>>d.legTime>>d.settle>>d.groundPause>>d.gaze.glanceIn>>rest)||
                !validPosition(d.waypointX,d.y,d.waypointZ)||!(d.cruiseHeight>=0&&d.cruiseHeight<=190)||!std::isfinite(d.gaze.glanceIn)||
                !(d.settle>=0&&d.settle<=2&&d.groundPause>=0&&d.groundPause<=20&&std::isfinite(d.legTime))||
                (rest!=int(DragonMotion::Idle)&&rest!=int(DragonMotion::Sit)&&rest!=int(DragonMotion::Sleep)))return false;
            d.resting=DragonMotion(rest);
        }else d.gaze.glanceIn=4+float(Hash(int(d.id),17,uint32_t(recipe.seed))%11);
        if(version>=4&&(!(in>>d.breedCooldown>>d.nextHover>>d.hoverTime>>d.hoverHeight>>d.breathCooldown)||
            !(d.breedCooldown>=0&&d.breedCooldown<=DaySeconds*DaysPerSeason+5&&std::isfinite(d.nextHover)&&d.hoverTime>=0&&d.hoverTime<=8&&std::isfinite(d.hoverHeight)&&d.breathCooldown>=0&&d.breathCooldown<=10)))return false;
        if(version>=5){
            if(!(in>>d.tamed>>d.bank>>d.pitch)||!std::isfinite(d.bank)||!std::isfinite(d.pitch))return false;
            d.riderRoll=d.id==mountedDragon?d.bank:0;d.roll.angle=d.bank-d.riderRoll;
        }
        if(version>=6&&(!(in>>d.trust>>d.feedCooldown>>d.provoked)||d.trust>20||
            !(d.feedCooldown>=0&&d.feedCooldown<=1.1f&&d.provoked>=0&&d.provoked<=10.f)))return false;
        if(version>=7){
            int order,focus;
            if(!(in>>order>>d.hunger>>focus>>d.quarryId)||order<0||order>int(DragonOrder::Roam)||
               !(d.hunger>=0&&d.hunger<=100)||focus<0||focus>int(DragonFocus::Animal))return false;
            d.order=DragonOrder(order);d.quarry=DragonFocus(focus);
        }
        if(version>=8&&!(in>>d.returningToOwner))return false;
        if(RetiredDragonBreed(d.breed)){
            if(d.id==mountedDragon)mountedDragon=0;
            continue;
        }
        d.motion=d.travel==DragonTravel::Cruising?DragonMotion::Glide:d.travel==DragonTravel::Approaching?DragonMotion::Land:
            d.travel==DragonTravel::Climbing?DragonMotion::Takeoff:d.resting;
        d.weights.fill(0);d.weights[size_t(d.motion)]=1;d.fadeFrom=d.weights;
        d.groundY=d.y;dragons.push_back(d);
    }
    if(mountedDragon&&(!Mount()||!Mount()->tamed||!Mount()->CanCarry()))return false;
    for(size_t i=0;i<eggs;++i){
        DragonNest n;
        if(!(in>>n.kind>>n.x>>n.y>>n.z>>n.remaining)||n.kind<0||(n.kind>=HatchCount&&!RetiredDragonNest(n.kind))||!Inside(n.x,n.y,n.z)||!(n.remaining>=0&&n.remaining<=60))return false;
        if(!RetiredDragonNest(n.kind))nests.push_back(n);
    }
    return true;
}
}

