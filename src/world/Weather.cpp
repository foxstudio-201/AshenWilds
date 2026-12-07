#include "world/LunarOrbits.h"
#include "world/Weather.h"
#include "world/Atmosphere.h"
#include "world/Overworld263.h"
#include <algorithm>
#include <string_view>
#include <cmath>

namespace wilds {
namespace {
float ramp(float a,float b,float value){
    float f=std::clamp((value-a)/(b-a),0.f,1.f);
    return f*f*(3-2*f);
}
}
WeatherFront FrontAt(int64_t seed,double x,double z,double seconds,float season){
    constexpr double cell=260.;
    const double u=(x-1.72*seconds)/cell,v=(z-.71*seconds)/cell;
    const int ix=int(std::floor(u)),iz=int(std::floor(v));
    const uint32_t salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^0x51ba439du;
    const float spring=std::cos((season-.5f)*1.5707963f);
    const float summer=std::cos((season-1.5f)*1.5707963f);
    const float autumn=std::cos((season-2.5f)*1.5707963f);
    WeatherFront result;
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
        auto h=Hash(ix+i,iz+j,salt);
        float strength=.46f+.54f*((h>>16)&255)/255.f;
        const double dx=(ix+i+.18+.64*(h&255)/255.-u)*cell;
        const double dz=(iz+j+.18+.64*((h>>8)&255)/255.-v)*cell;
        float distance=float(std::sqrt(dx*dx+.88*dz*dz));
        float bank=1-ramp(18,92+strength*104,distance);
        float cloud=bank*strength;
        result.cloud=std::max(result.cloud,cloud);
        // Dry cloud banks still shade the landscape. Only moist fronts produce precipitation.
        bool thunderCell=(h>>24)%4==0&&strength>.81f;
        if(!thunderCell&&((h>>24)&255)/255.f>.42f+.11f*spring)continue;
        float rain=ramp(.39f-.065f*spring,.86f-.035f*spring,cloud);
        result.precipitation=std::max(result.precipitation,rain);
        result.storm=std::max(result.storm,ramp(.62f-.10f*summer,.91f-.055f*summer,cloud));
        if((h>>24)%4==0&&strength>.81f&&distance<125){
            double cycle=192.+double((h>>10)%92);
            double age=std::fmod(seconds+double(h%2039),cycle);
            if(age<0)age+=cycle;
            float life=ramp(0,20,float(age))*(1-ramp(float(cycle-31),float(cycle-4),float(age)));
            float vortex=ramp(.81f-.05f*summer,.96f-.025f*summer,strength)*(1-ramp(40,125,distance))*life;
            if(vortex>result.vortex){result.vortex=vortex;result.centerX=float(x+dx);result.centerZ=float(z+dz);result.grade=1+int(((h>>5)^h)%5);}
        }
    }
    result.wind=.24f+.11f*autumn+.61f*result.precipitation+1.65f*result.storm+.55f*result.vortex;
    return result;
}
float SnowFraction(Habitat biome,float height,bool modern){
    float line=modern?146.f:65.f;
    if(biome==Habitat::Alpine)return 1.f;
    if(biome==Habitat::Taiga)line-=modern?24.f:9.f;
    if(biome==Habitat::Desert||biome==Habitat::Jungle)line+=15.f;
    return ramp(line-6,line+6,height);
}
void VoxelWorld::FastForwardTo(double target){
    clockDistance=std::fmod(target-dayTime+DaySeconds,DaySeconds);
    clockDuration=std::min(4.,clockDistance);
    clockElapsed=0;
}
void VoxelWorld::AdvanceClock(double dt){
    double advance=std::max(0.,dt);
    if(clockElapsed<clockDuration){
        const double end=std::min(clockDuration,clockElapsed+advance);
        auto ease=[](double t){return t*t*(3.-2.*t);};
        advance+=(clockDistance-clockDuration)*(ease(end/clockDuration)-ease(clockElapsed/clockDuration));
        clockElapsed=end;
        if(end==clockDuration)clockDuration=clockDistance=clockElapsed=0;
    }
    double clock=dayTime+advance;
    const auto elapsed=calendarDay+static_cast<unsigned>(clock/DaySeconds);
    calendarYear+=elapsed/(4*DaysPerSeason);
    calendarDay=elapsed%(4*DaysPerSeason);
    dayTime=std::fmod(clock,DaySeconds);
}
float SpringBloom(float phase){
    float distance=std::abs(std::remainder(phase-.5f,4.f));
    return 1-ramp(.2f,.9f,distance);
}
std::array<float,3> SeasonPigment(float phase){
    constexpr float tone[4][3]={{.90f,1.33f,.57f},{.71f,1.18f,.53f},{1.64f,.90f,.34f},{1.02f,1.12f,1.14f}};
    float center=phase+3.5f;int a=int(center)%4,b=(a+1)%4;
    float t=center-std::floor(center);t=t*t*(3-2*t);
    std::array<float,3> rgb{};
    for(int i=0;i<3;++i)rgb[i]=tone[a][i]+(tone[b][i]-tone[a][i])*t;
    return rgb;
}
LocalClimate ClimateAt(const VoxelWorld& w,float x,float y,float z,const WeatherFront& front){
    const auto& column=w.At(int(std::floor(x)),int(std::floor(z)));
    std::string_view name=column.biomeName;
    bool polar=column.habitat==Habitat::Alpine||name.find("rozen")!=name.npos||name.find("nowy")!=name.npos||name=="Ice spikes"||name=="Grove";
    float base=16;
    switch(column.habitat){
    case Habitat::Desert:base=34;break;
    case Habitat::Savanna:case Habitat::Jungle:base=29;break;
    case Habitat::Taiga:base=5;break;
    default:break;
    }
    if(polar)base=-13;
    float cycle=std::cos((w.SeasonPhase()-1.5f)*1.5707963f);
    float sun=eaturm::solarDirection({x,y,z},w.OrbitalDay()).y;
    const float climateY=w.recipe.terrain==TerrainPreset::FloatingIslands?y-96.f:y;
    const float cooling=std::clamp(climateY-(w.Modern()?62.f:float(w.SeaCell())),0.f,650.f)*.13f;
    float temp=base+cycle*(base>27?5:12)+sun*3-cooling-front.precipitation*3;
    float snow=std::max(SnowFraction(column.habitat,climateY,w.Modern()),1-ramp(-1.5f,2.5f,temp));
    return {temp,polar?1.f:snow};
}
float RainReserve(int64_t seed,double x,double z,double seconds,float season){
    float wet=0;
    for(int age=144;age>=0;age-=8){
        float rain=FrontAt(seed,x,z,seconds-age,season).precipitation;
        wet=std::clamp(wet+.25f*rain-.061f*(1-rain),0.f,1.f);
    }
    return wet;
}
std::array<float,3> SkyPigment(Habitat h){
    switch(h){
    case Habitat::Desert:return {1.23f,1.f,.69f};
    case Habitat::Savanna:return {1.14f,1.04f,.81f};
    case Habitat::Forest:return {.84f,1.08f,.91f};
    case Habitat::Jungle:case Habitat::Marsh:return {.76f,1.12f,.91f};
    case Habitat::Taiga:return {.77f,1.05f,.97f};
    case Habitat::Alpine:return {.91f,1.03f,1.13f};
    default:return {1,1,1};
    }
}
float VoxelWorld::WeatherBlend()const{
    return ramp(0,WeatherBlendSeconds,weatherBlendAge_);
}
void VoxelWorld::ChangeWeather(double target){
    float blend=WeatherBlend();
    for(auto& past:pastWeather_){past.offset+=weatherTime-target;past.weight*=1-blend;}
    std::erase_if(pastWeather_,[](auto p){return p.weight<.0001f;});
    if(blend>.0001f)pastWeather_.push_back({weatherTime-target,blend});
    if(pastWeather_.size()>6){
        auto least=std::min_element(pastWeather_.begin(),pastWeather_.end(),[](auto a,auto b){return a.weight<b.weight;});
        pastWeather_.erase(least);
    }
    float total=0;for(auto p:pastWeather_)total+=p.weight;
    for(auto& p:pastWeather_)p.weight/=total;
    weatherTime=target;weatherBlendAge_=0;
}
WeatherFront VoxelWorld::WeatherAt(double x,double z)const{
    auto current=FrontAt(recipe.seed,x,z,weatherTime,SeasonPhase());
    auto adjusted=[&](WeatherFront front){
        front.wind-=1.65f*front.storm*(1-weatherStrength.storm)+.55f*front.vortex*(1-weatherStrength.tornado);
        front.storm*=weatherStrength.storm;
        front.vortex*=weatherStrength.tornado;
        return front;
    };
    if(pastWeather_.empty())return adjusted(current);
    WeatherFront result;float t=WeatherBlend();
    auto add=[&](const WeatherFront& f,float weight){
        result.cloud+=f.cloud*weight;result.precipitation+=f.precipitation*weight;
        result.wind+=f.wind*weight;result.storm+=f.storm*weight;
        if(f.vortex*weight>result.vortex){
            result.vortex=f.vortex*weight;result.centerX=f.centerX;result.centerZ=f.centerZ;result.grade=f.grade;
        }
    };
    add(current,t);
    for(auto past:pastWeather_)add(FrontAt(recipe.seed,x,z,weatherTime+past.offset,SeasonPhase()),past.weight*(1-t));
    return adjusted(result);
}
float VoxelWorld::GroundRain(double x,double z)const{
    float reserve=RainReserve(recipe.seed,x,z,weatherTime,SeasonPhase());
    if(pastWeather_.empty())return reserve;
    float t=WeatherBlend();reserve*=t;
    for(auto past:pastWeather_)reserve+=(1-t)*past.weight*RainReserve(recipe.seed,x,z,weatherTime+past.offset,SeasonPhase());
    return reserve;
}
float Traveler::ThermalStress()const{
    return std::clamp(std::max(35.8f-bodyTemperature,bodyTemperature-37.8f)/3.f,0.f,1.f);
}
void VoxelWorld::StepTemperature(float dt){
    thermalClock_+=dt;
    if(thermalClock_<.5f)return;
    float elapsed=thermalClock_;thermalClock_=0;
    auto& p=player;
    const int x=int(std::floor(p.x)),y=int(std::floor(p.y+.1f)),z=int(std::floor(p.z));
    if(recipe.mode==Mode::Creative){p.bodyTemperature=37;p.thermalDamage=0;return;}
    float nearest=64.f;
    for(int cz=(z-7)>>4;cz<=(z+7)>>4;++cz)for(int cx=(x-7)>>4;cx<=(x+7)>>4;++cx){
        int ceiling=Modern()?NativeChunk(cx*Chunk,cz*Chunk).lavaCeiling:FloorY()-1;
        auto it=lavaCeilings_.find({cx,cz});
        if(it!=lavaCeilings_.end())ceiling=std::max(ceiling,it->second);
        if(ceiling<y-7)continue;
        for(int qz=std::max(z-7,cz*Chunk);qz<=std::min(z+7,cz*Chunk+Chunk-1);++qz)
            for(int qx=std::max(x-7,cx*Chunk);qx<=std::min(x+7,cx*Chunk+Chunk-1);++qx){
                float a=qx+.5f-p.x,c=qz+.5f-p.z,ac=a*a+c*c;
                if(ac>=nearest)continue;
                for(int qy=std::min(ceiling,y+7);qy>=y-7;--qy){
                    float b=qy-p.y,d=ac+b*b;
                    if(d<nearest&&Lava({qx,qy,qz})&&!Lava({qx,qy+1,qz}))nearest=d;
                }
            }
    }
    float ambient=ClimateAt(*this,p.x,p.y,p.z,WeatherAt(p.x,p.z)).celsius;
    float warmth=(HasItemTag(p.belt[p.selected].type,ItemTag::LightSource)||HasItemTag(p.Offhand().type,ItemTag::LightSource))?5.f:0.f;
    auto warm=[&](float sx,float sy,float sz,float radius,float peak){
        float dx=sx-p.x,dy=sy-(p.y+.8f),dz=sz-p.z;
        warmth=std::max(warmth,peak*std::max(0.f,1.f-std::sqrt(dx*dx+dy*dy+dz*dz)/radius));
    };
    for(auto key:torches_){auto q=Decode(key);warm(q.x+.5f,q.y+.7f,q.z+.5f,6.f,19.f);}
    warm(beacon.x+.5f,beacon.y+4.6f,beacon.z+.5f,7.f,24.f);
    for(const auto& [key,grid]:benches_)if(grid->kiln&&grid->Heat()>21.f){
        auto a=grid->anchor;warm(a.x+.5f,a.y+.55f,a.z+.5f,5.f,(grid->Heat()-20.f)*.052f);
    }
    auto pit=FirePit();
    if(std::abs(pit.x-p.x)<8&&std::abs(pit.z-p.z)<8&&Get(pit.x,pit.y,pit.z)==Block::Flagstone&&
       Get(pit.x,pit.y+1,pit.z)==Block::Air&&!Water(pit.x,pit.y+1,pit.z))warm(pit.x+.5f,pit.y+1.5f,pit.z+.5f,7.f,24.f);
    warmth=std::max(warmth,58.f*(1.f-std::sqrt(nearest)/8.f));
    int head=int(std::floor(p.y+p.Eye()));
    bool immersed=p.y+p.Eye()<head+WaterHeight(x,head,z)&&Water(x,head,z)>0;
    if(immersed){
        int top=head;
        while(top<head+32&&Water(x,top+1,z))++top;
        float depth=top+WaterHeight(x,top,z)-(p.y+p.Eye());
        ambient=std::min(ambient,22.f)-9.f-std::min(26.f,depth)*.75f;
    }
    ambient+=warmth;
    bool contact=false;
    for(int ix=int(std::floor(p.x-.2999f));ix<=int(std::floor(p.x+.2999f))&&!contact;++ix)
        for(int iz=int(std::floor(p.z-.2999f));iz<=int(std::floor(p.z+.2999f))&&!contact;++iz)
            for(int iy=int(std::floor(p.y));iy<=int(std::floor(p.y+p.Height()-.0001f));++iy){
                float level=LavaHeight({ix,iy,iz});
                if(level>0&&p.y<iy+level){contact=true;break;}
            }
    float target=std::clamp(37.f+.18f*(std::min(0.f,ambient-9.f)+std::max(0.f,ambient-28.f)),24.f,48.f);
    if(contact)target=48.f;
    const float airExchange=1.f-atmosphere::spaceFraction(p.y);
    p.bodyTemperature=std::lerp(p.bodyTemperature,target,1-std::exp(-elapsed*airExchange/(contact?4.f:immersed?20.f:38.f)));
    float harm=std::max({0.f,34.3f-p.bodyTemperature,p.bodyTemperature-39.3f})*.8f+(contact?12.f:0.f);
    p.thermalDamage+=harm*elapsed;
    int damage=int(p.thermalDamage);p.thermalDamage-=damage;
    if(p.health>0&&damage>=p.health)p.deathCause=contact?Traveler::Cause::Lava:p.bodyTemperature<34.3f?Traveler::Cause::Cold:Traveler::Cause::Heat;
    p.health=std::max(0,p.health-damage);
}
void VoxelWorld::StepWeather(float dt){
    weatherTime+=dt;
    weatherBlendAge_=std::min(WeatherBlendSeconds,weatherBlendAge_+dt);
    if(weatherBlendAge_>=WeatherBlendSeconds)pastWeather_.clear();
    auto front=WeatherAt(player.x,player.z);
    vortex={};
    if(front.vortex>.025f){
        int x=int(std::floor(front.centerX)),z=int(std::floor(front.centerZ));
        Block surface;float y=RainSurface(x,z,surface);
        vortex={front.centerX,y,front.centerZ,front.vortex,(2.f+front.grade*1.12f)*front.vortex,front.grade,surface==Block::Water};
    }
    ScourVortex(dt);
    SettleDebris(dt);
}
void VoxelWorld::ScourVortex(float dt){
    const float pull=weatherStrength.pull;
    if(pull<=0||vortex.power<.43f){scourColumns_.clear();stripRadius_=0;return;}
    if((stormTick_+=dt*pull)<.08f)return;
    stormTick_=std::fmod(stormTick_,.08f);
    float r=vortex.radius;
    if(std::hypot(vortex.x-stripX_,vortex.z-stripZ_)>24){scourColumns_.clear();stripRadius_=0;}
    if(stripRadius_==0||std::hypot(vortex.x-stripX_,vortex.z-stripZ_)>.65f||std::abs(r-stripRadius_)>.6f){
        for(int z=int(std::floor(vortex.z-r));z<=int(std::floor(vortex.z+r));++z)
            for(int x=int(std::floor(vortex.x-r));x<=int(std::floor(vortex.x+r));++x){
                float d=std::hypot(x+.5f-vortex.x,z+.5f-vortex.z);
                if(d>r||(stripRadius_>0&&std::hypot(x+.5f-stripX_,z+.5f-stripZ_)<=stripRadius_))continue;
                auto top=At(x,z).height;
                int depth=1+int((1-d/std::max(.1f,r))*vortex.grade*.65f);
                scourColumns_.push_back({x,std::max(FloorY()+1,top-depth+1),z});
            }
        stripX_=vortex.x;stripZ_=vortex.z;stripRadius_=r;
    }
    int budget=3+3*vortex.grade;
    while(budget-->0&&!scourColumns_.empty()){
        auto column=scourColumns_.back();scourColumns_.pop_back();
        Block surface;float roof=RainSurface(column.x,column.z,surface);
        if(surface==Block::Water||surface==TerrainLava)continue;
        int top=std::min(TopY(),int(std::ceil(roof))+1);
        for(int y=top;y>=column.y;--y){
            Cell cell{column.x,y,column.z};Block block=Get(cell.x,cell.y,cell.z);
            if(block==Block::Air||block==Block::Water||block==TerrainLava)continue;
            if(!Set(cell,Block::Air))break;
            auto h=Hash(cell.x,cell.z,uint32_t(recipe.seed)^++stormSerial_);
            if(debris.size()<192){
                float dx=cell.x+.5f-vortex.x,dz=cell.z+.5f-vortex.z;
                debris.push_back({block,cell.x+.5f,cell.y+.5f,cell.z+.5f,-dz*pull,(5.f+vortex.grade)*pull,dx*pull,
                                  0,1.1f+float((h>>8)&255)*.012f,(h%3)==0});
            }else Drop(cell,block);
            if(y>column.y)scourColumns_.insert(scourColumns_.begin(),column);
            break;
        }
    }
}
void VoxelWorld::SettleDebris(float dt){
    std::erase_if(debris,[&](WindborneBlock& b){
        float dx=b.x-vortex.x,dz=b.z-vortex.z,r=std::max(.5f,std::hypot(dx,dz));
        bool orbit=weatherStrength.pull>0&&vortex.power>.25f&&b.age<b.release&&r<15+vortex.radius;
        b.age+=dt;
        if(orbit){
            float speed=(7.f+2*vortex.grade)*weatherStrength.pull,ring=1.5f+.32f*std::max(0.f,b.y-vortex.y);
            float inward=std::clamp((r-ring)*2.f,-5.f,15.f)*weatherStrength.pull;
            float follow=1-std::exp(-4.f*dt);
            b.vx=std::lerp(b.vx,(-dx*inward-dz*speed)/r,follow);
            b.vz=std::lerp(b.vz,(-dz*inward+dx*speed)/r,follow);
            b.vy=std::lerp(b.vy,(4.f+vortex.grade*1.65f)*weatherStrength.pull,follow);
            if(b.age>=b.release){
                b.vx=(b.vx+dx/r*speed)*weatherStrength.eject;
                b.vz=(b.vz+dz/r*speed)*weatherStrength.eject;
                b.vy=(b.vy+3)*weatherStrength.eject;
            }
        }else{b.vy=std::max(-34.f,b.vy-19.f*dt);b.vx*=std::exp(-.19f*dt);b.vz*=std::exp(-.19f*dt);}
        float elapsed=0;
        while(elapsed<dt){
            float step=std::min(.018f,dt-elapsed);elapsed+=step;
            float x=b.x+b.vx*step,y=b.y+b.vy*step,z=b.z+b.vz*step;
            Cell site{int(std::floor(x)),int(std::floor(y-.31f)),int(std::floor(z))};
            if(!Inside(site.x,site.y,site.z)||site.y<FloorY()||site.y>TopY()||b.age>25.f){
                Cell drop{int(std::floor(b.x)),std::clamp(int(std::floor(b.y)),FloorY()+1,TopY()),int(std::floor(b.z))};
                Drop(drop,b.type);return true;
            }
            float solid=SolidHeight(Get(site.x,site.y,site.z));
            if(solid>0&&y-.31f<site.y+solid){
                if(orbit&&b.age<.4f){b.vy=std::max(4.f,b.vy);b.y+=b.vy*step;continue;}
                bool fromAbove=b.vy<0&&b.y-.31f>=site.y+solid-.04f;
                Cell landing{site.x,site.y+1,site.z};
                bool hitsPlayer=std::abs(player.x-(landing.x+.5f))<.81f&&std::abs(player.z-(landing.z+.5f))<.81f&&
                                player.y+player.Height()>landing.y&&player.y<landing.y+1;
                if(!fromAbove||hitsPlayer||b.shatter||Get(landing.x,landing.y,landing.z)!=Block::Air||!Set(landing,b.type)){
                    Cell last{int(std::floor(b.x)),int(std::floor(b.y)),int(std::floor(b.z))};
                    Drop(fromAbove?landing:last,b.type);
                }
                return true;
            }
            b.x=x;b.y=y;b.z=z;
        }
        return false;
    });
}
int VoxelWorld::ColumnRoofBound(int x,int z)const{
    int top=At(x,z).height+1;
    if(Modern())top=std::max(top,int(NativeChunk(x,z).rainTop[(z&15)*16+(x&15)]));
    if(auto it=editTops_.find({x,z});it!=editTops_.end())top=std::max(top,it->second);
    return std::min(top,TopY());
}
float VoxelWorld::RainSurface(int x,int z,Block& material)const{
    for(int y=ColumnRoofBound(x,z);y>=FloorY();--y){
        Block b=Get(x,y,z);
        if(IsSolid(b)||b==TerrainLava){material=b;return y+(b==TerrainLava?LavaHeight({x,y,z}):SolidHeight(b));}
        if(Water(x,y,z)){material=Block::Water;return y+WaterHeight(x,y,z);}
    }
    material=Block::Air;return float(FloorY());
}
}
