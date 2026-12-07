#include "world/LunarOrbits.h"
#include "render/WeatherEffects.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
void vertex(Vector3 p){rlVertex3f(p.x,p.y,p.z);}
void triangle(Vector3 a,Vector3 b,Vector3 c){vertex(a);vertex(b);vertex(c);}
void ribbon(Vector3 a,Vector3 b,Vector3 right,float width){
    auto r=Vector3Scale(right,width);
    auto l0=Vector3Subtract(a,r),r0=Vector3Add(a,r),l1=Vector3Subtract(b,r),r1=Vector3Add(b,r);
    triangle(l0,r0,r1);triangle(l0,r1,l1);
}
Vector3 pigment(const VoxelWorld& w,float x,float z){
    int gx=int(std::floor(x/12))*12,gz=int(std::floor(z/12))*12;
    auto tap=[&](int xx,int zz){auto c=SkyPigment(w.At(xx,zz).habitat);return Vector3{c[0],c[1],c[2]};};
    return Vector3Lerp(Vector3Lerp(tap(gx,gz),tap(gx+12,gz),(x-gx)/12),
                       Vector3Lerp(tap(gx,gz+12),tap(gx+12,gz+12),(x-gx)/12),(z-gz)/12);
}
}
float WeatherEffects::Random(){random_=random_*1664525u+1013904223u;return (random_>>8)*(1.f/16777216.f);}
void WeatherEffects::Reset(){
    initialized_=false;particles_.clear();splashes_.clear();pools_.clear();poolTiles_.clear();look={};front_={};
    for(auto& r:roofs_)r.x=INT32_MIN;
    for(auto& r:roofChunks_)r.x=INT32_MIN;
    drops_={};budget_=lensBudget_=poolTimer_=0;boltAge_=10;soundDelay_=-1;strikeSlot_=-1;
    mistCached_=false;environmentExposure=1;rainAudio=galeAudio=vortexAudio=thunder=0;
}
CatchSurface WeatherEffects::Surface(const VoxelWorld& w,float x,float z){
    int xx=int(std::floor(x)),zz=int(std::floor(z));auto& cached=roofs_[(zz&63)*64+(xx&63)];
    const int cx=xx>>4,cz=zz>>4;
    auto& region=roofChunks_[(cz&7)*8+(cx&7)];
    if(region.x!=cx||region.z!=cz||region.map!=w.mapRevision||region.light!=w.LightRevision()){
        auto revision=w.SurveyStamp(0,{cx,cz});
        region={cx,cz,w.mapRevision,w.LightRevision(),revision?revision:w.LightRevision()};
    }
    const auto revision=region.stamp;
    if(cached.x!=xx||cached.z!=zz||surfaceTime_>=cached.expires||cached.revision!=revision){
        cached.x=xx;cached.z=zz;cached.revision=revision;
        cached.expires=surfaceTime_+1.8+(Hash(xx,zz,93)&255)/256.;
        cached.hit.y=w.RainSurface(xx,zz,cached.hit.type);
    }
    return cached.hit;
}
void WeatherEffects::UpdatePools(const VoxelWorld& w,Vector3 eye){
    pools_.clear();
    if(poolRadius_==0){poolTiles_.clear();return;}
    const int reach=poolRadius_+1;
    std::erase_if(poolTiles_,[&](const auto& entry){
        return std::abs(entry.first.first+4-eye.x)>reach+8||std::abs(entry.first.second+4-eye.z)>reach+8;
    });
    struct Due {int x,z;double sampled;float distance;};
    std::vector<Due> due;
    for(int z=int(std::floor((eye.z-reach)/8))*8;z<=eye.z+reach;z+=8)
        for(int x=int(std::floor((eye.x-reach)/8))*8;x<=eye.x+reach;x+=8){
            float d=std::hypot(eye.x-x-4,eye.z-z-4);
            if(d>reach+6)continue;
            auto& tile=poolTiles_[{x,z}];
            if(tile.sampled<0||surfaceTime_-tile.sampled>.45)due.push_back({x,z,tile.sampled,d});
        }
    std::sort(due.begin(),due.end(),[](const Due& a,const Due& b){
        if(a.sampled!=b.sampled)return a.sampled<b.sampled;
        return a.distance<b.distance;
    });
    for(size_t i=0;i<std::min<size_t>(due.size(),12);++i){
        auto& entry=due[i];auto& tile=poolTiles_[{entry.x,entry.z}];
        SamplePools(w,entry.x,entry.z,tile);tile.sampled=surfaceTime_;
    }
    for(const auto& [key,tile]:poolTiles_)for(const auto& pool:tile.patches){
        float dx=pool.corner.x+.5f-eye.x,dz=pool.corner.z+.5f-eye.z;
        if(dx*dx+dz*dz<=reach*reach&&std::abs(pool.corner.y-eye.y)<=poolRadius_+1)
            pools_.push_back(pool);
    }
}
void WeatherEffects::SamplePools(const VoxelWorld& w,int west,int north,PoolTile& tile){
    tile.patches.clear();
    const float a=w.GroundRain(west,north),b=w.GroundRain(west+8,north),
                c=w.GroundRain(west,north+8),d=w.GroundRain(west+8,north+8);
    if(std::max({a,b,c,d})<.075f)return;
    const auto front=w.WeatherAt(west+4,north+4);
    std::array<float,100> liquidFraction;liquidFraction.fill(-1);
    auto water=[&](int x,int z){return std::lerp(std::lerp(a,b,x/8.f),std::lerp(c,d,x/8.f),z/8.f);};
    for(int iz=0;iz<8;++iz)for(int ix=0;ix<8;++ix){
        int x=west+ix,z=north+iz;
        auto top=Surface(w,float(x),float(z));
        Block base=SlabBase(top.type);
        if(SlabFor(base)==Block::Air||base==Block::Snow||IsIce(base))continue;
        auto wet=[&](int dx,int dz){
            float sum=0;int count=0;
            for(int j=-1;j<=0;++j)for(int i=-1;i<=0;++i){
                int xx=x+dx+i,zz=z+dz+j;
                auto other=Surface(w,float(xx),float(zz));Block material=SlabBase(other.type);
                if(std::abs(other.y-top.y)>.04f||SlabFor(material)==Block::Air)continue;
                if(IsIce(material)||material==Block::Snow)continue;
                auto& liquid=liquidFraction[(zz-north+1)*10+xx-west+1];
                if(liquid<0)liquid=1-ClimateAt(w,float(xx),other.y,float(zz),front).snow;
                float drain=material==Block::Sand?.32f:material==Block::Gravel?.24f:.06f;
                sum+=std::max(0.f,water(ix+dx,iz+dz)*liquid-drain);++count;
            }
            return sum/std::max(1,count);
        };
        Pool patch{{float(x),top.y+.008f,float(z)},{wet(0,0),wet(0,1),wet(1,1),wet(1,0)}};
        if(*std::max_element(patch.water.begin(),patch.water.end())<=.045f)continue;
        constexpr int nx[]={-1,1,0,0,-1,1,1,-1},nz[]={0,0,-1,1,-1,-1,1,1};
        for(int k=0;k<8;++k){
            auto other=Surface(w,float(x+nx[k]),float(z+nz[k]));
            if(std::abs(other.y-top.y)>.04f||SlabFor(SlabBase(other.type))==Block::Air||other.type==Block::Snow||IsIce(BuildingMaterial(other.type)))
                patch.edges|=1<<k;
        }
        tile.patches.push_back(patch);
    }
}
void WeatherEffects::UpdateMist(const VoxelWorld& w,Vector3 eye,uint32_t seed){
    constexpr int spacing=WeatherLook::MistSpacing,side=WeatherLook::MistSide;
    auto origin=[](float p){return (std::floor(p/spacing)-side/2)*spacing+spacing/2;};
    const Vector2 start{origin(eye.x),origin(eye.z)};
    if(mistCached_&&start.x==look.mistOrigin.x&&start.y==look.mistOrigin.y)return;
    mistCached_=true;look.mistOrigin=start;
    look.mistBounds={10000.f,-10000.f};
    for(int j=0;j<side;++j)for(int i=0;i<side;++i){
        int x=int(start.x)+i*spacing,z=int(start.y)+j*spacing;
        const auto col=w.At(x,z);
        auto& node=look.mistField[j*side+i];node={};
        Vector3 tint;
        float coverage;
        switch(col.habitat){
        case Habitat::Marsh:  tint={.68f,1,.78f};coverage=.92f;break;
        case Habitat::River:  tint={.68f,.91f,1};coverage=.87f;break;
        case Habitat::Jungle: tint={.70f,1,.85f};coverage=.78f;break;
        case Habitat::Forest: tint={.79f,1,.86f};coverage=.64f;break;
        case Habitat::Taiga:  tint={.71f,.84f,1};coverage=.65f;break;
        case Habitat::Alpine: tint={.85f,.90f,1};coverage=.48f;break;
        case Habitat::Beach:  tint={.83f,.94f,1};coverage=.50f;break;
        case Habitat::Meadow:case Habitat::Plains:
            tint={1,.93f,.81f};coverage=.43f;break;
        default:continue;
        }
        float ground=col.height+1.f;
        // Nearby samples stay inside this terrain chunk. Valleys retain mist, ridges disperse it.
        float rim=.25f*(w.At(x-6,z).height+w.At(x+6,z).height+w.At(x,z-6).height+w.At(x,z+6).height);
        float basin=std::clamp((rim-col.height)*.06f,-.28f,.24f);
        float patch=TerrainNoise(x/92.f,z/92.f,seed^0x4dd760b1u);
        float density=coverage*std::clamp((coverage+basin+patch-1.f)*3.6f,0.f,1.f);
        if(density<=0)continue;
        ground=std::max(ground,float(w.SeaCell()+1));
        node={ground,tint.x*density,tint.y*density,tint.z*density};
        look.mistBounds.x=std::min(look.mistBounds.x,ground-.4f);
        look.mistBounds.y=std::max(look.mistBounds.y,ground+8.5f);
    }
}
void WeatherEffects::Step(const VoxelWorld& w,Camera3D camera,float dt,int puddleRadius,bool mistEnabled){
    if(poolRadius_!=puddleRadius){poolRadius_=puddleRadius;poolTimer_=0;}
    auto seed=Hash(0,0,uint32_t(w.recipe.seed)^uint32_t(uint64_t(w.recipe.seed)>>32));
    basinOffset_={float(seed&1023),float((seed>>10)&1023)};
    dt=std::clamp(dt,0.f,.15f);clock_=w.weatherTime;solarElevation_=eaturm::solarDirection(camera.position,w.OrbitalDay()).y;
    Vector3 eye=camera.position;
    // Precipitation is below the weather deck, even when looking at it from above.
    const float ceiling=w.recipe.terrain==TerrainPreset::FloatingIslands?270.f:205.f;
    const float weatherWeight=std::clamp((ceiling+120.f-eye.y)/120.f,0.f,1.f);
    if(weatherWeight==0){
        if(initialized_)Reset();
        look.islandClouds=w.recipe.terrain==TerrainPreset::FloatingIslands;
        return;
    }
    bool first=!initialized_||Vector3DistanceSqr(lastEye_,eye)>32*32;
    if(first){Reset();initialized_=true;random_=Hash(int(eye.x),int(eye.z),uint32_t(w.recipe.seed)+53);}
    surfaceTime_+=dt;
    lastEye_=eye;front_=w.WeatherAt(eye.x,eye.z);
    front_.precipitation*=weatherWeight;front_.storm*=weatherWeight;front_.vortex*=weatherWeight;
    front_.wind*=weatherWeight;front_.cloud*=weatherWeight;
    const auto& f=front_;
    look.islandClouds=w.recipe.terrain==TerrainPreset::FloatingIslands;
    look.pigment=pigment(w,eye.x,eye.z);look.cloud=f.cloud;look.wind=f.wind;look.storm=f.storm;
    auto bank=[&](int dx,int dz){return w.WeatherAt(eye.x+dx,eye.z+dz).cloud*weatherWeight;};
    look.banks={bank(-90,0),bank(90,0),bank(0,-90),bank(0,90)};
    float snow=ClimateAt(w,eye.x,eye.y,eye.z,f).snow;
    bool exposed=eye.y>=Surface(w,eye.x,eye.z).y&&w.player.y+w.player.Eye()>=Surface(w,w.player.x,w.player.z).y;
    float air=1;
    if(eye.y+1<Surface(w,eye.x,eye.z).y){
        air=0;
        constexpr int sx[]={0,-4,4,0,0},sz[]={0,0,0,-4,4};
        for(int i=0;i<5;++i){
            int x=int(std::floor(eye.x))+sx[i],z=int(std::floor(eye.z))+sz[i];
            float roof=std::min(float(w.At(x,z).height+1),Surface(w,float(x),float(z)).y);
            air=std::max(air,std::clamp((eye.y-roof+7.f)/6.f,0.f,1.f));
        }
    }
    look.outdoorView=first?air:std::lerp(look.outdoorView,air,1-std::exp(-dt*5));
    if(mistEnabled)UpdateMist(w,eye,seed);
    look.mistExposure=mistEnabled&&look.mistBounds.y>look.mistBounds.x?look.outdoorView*weatherWeight:0;
    float open=exposed?1.f:.28f*air;
    environmentExposure=first?open:std::lerp(environmentExposure,open,1-std::exp(-dt*3));
    float shelter=exposed?1.f:.18f;
    rainAudio=f.precipitation*(1-snow)*shelter;galeAudio=f.storm*shelter;vortexAudio=f.vortex*shelter;
    for(auto& d:drops_)d.age+=dt;
    if(exposed)lensBudget_+=dt*f.precipitation*(1-snow)*4.2f;
    if(lensBudget_>=1){
        lensBudget_-=1;auto& d=drops_[lensIndex_++%drops_.size()];
        float size=Random();
        d={Random(),.12f+Random()*1.06f,.019f+size*size*.034f,0,2.1f+Random()*2.6f,
           .14f+size*.36f,.22f+Random()*.68f,1.6f+Random()*4.1f,.78f+Random()*.81f};
    }
    for(size_t i=0;i<drops_.size();++i){
        auto& d=drops_[i];float a=d.age/d.life;
        if(a>=1){look.lens[i]={};continue;}
        float travel=d.speed*a*a;
        float opacity=std::min(1.f,d.age*5)*std::min(1.f,(1-a)*4);
        look.lens[i]={d.x,d.y-travel,d.size,opacity};
        look.lensShape[i]={d.curve,float(i)*2.39f+d.x*5,d.stretch,std::min(d.length,travel/d.size+.4f)};
    }
    std::erase_if(splashes_,[&](Splash& s){s.age+=dt;return s.age>.22f;});
    std::erase_if(particles_,[&](Particle& p){
        if(f.vortex>.08f){
            float dx=p.p.x-f.centerX,dz=p.p.z-f.centerZ,r=std::hypot(dx,dz);
            float turn=dt*f.vortex*std::max(0.f,1-r/16.f)*2.25f;
            p.p.x-=dz*turn;p.p.z+=dx*turn;p.p.y+=turn*1.4f;
        }
        p.p=Vector3Add(p.p,Vector3Scale(p.v,dt));
        if(p.snow)p.p.x+=dt*.45f*std::sin(float(std::fmod(clock_,100.))*2+p.p.z);
        if(Vector3DistanceSqr(p.p,eye)>26*26||p.p.y<eye.y-12)return true;
        auto hit=Surface(w,p.p.x,p.p.z);
        if(p.p.y>hit.y)return false;
        if(!p.snow&&p.p.y>hit.y-1&&splashes_.size()<140&&Random()<.45f)
            splashes_.push_back({{p.p.x,hit.y+.015f,p.p.z},0,.6f+Random()*.65f});
        return true;
    });
    budget_+=(first?1.0f:dt)*f.precipitation*std::lerp(800.f+300*f.storm,220.f,snow);
    while(budget_>=1){
        --budget_;if(particles_.size()>=1450)break;
        float a=Random()*2*PI,r=std::sqrt(Random())*16;
        float size=.7f+.6f*Random();bool flake=Random()<snow;
        Vector3 p{eye.x+std::cos(a)*r,eye.y+8+Random()*5,eye.z+std::sin(a)*r};
        if(first)p.y=eye.y-5+Random()*18;
        else if(flake&&Random()<.72f){
            float offset=(Random()-.5f)*24;
            p={eye.x-11.5f-offset*.40f,eye.y-4+Random()*16,eye.z-4.6f+offset};
        }
        if(p.y<Surface(w,p.x,p.z).y)continue;
        float drift=flake?.38f:1.f;
        Vector3 v{(.8f+f.wind*2.7f)*size*drift,flake?-(1.5f+size):-(16+size*5),(.4f+f.wind*1.3f)*size*drift};
        particles_.push_back({p,v,size,flake});
    }
    budget_=std::min(budget_,1.f);
    if((poolTimer_-=dt)<=0){UpdatePools(w,eye);poolTimer_=poolRadius_>32?.04f:.12f;}
    if(f.vortex>.01f){
        auto foot=Surface(w,f.centerX,f.centerZ);
        waterspout_=foot.type==Block::Water;funnel_={f.centerX,foot.y,f.centerZ};
    }
    thunder=0;boltAge_+=dt;
    int64_t slot=int64_t(std::floor(clock_/12));
    uint32_t key=Hash(int(std::floor(eye.x/180)),int(std::floor(eye.z/180)),uint32_t(w.recipe.seed)^uint32_t(slot));
    double elapsed=std::fmod(clock_,12.)-(2.+(key%680)*.01);
    if(slot!=strikeSlot_&&elapsed>=0&&elapsed<std::max(.15f,dt+.01f)&&f.storm>.46f){
        strikeSlot_=slot;boltSeed_=key;boltAge_=float(elapsed);
        float angle=(key>>8)*.00071f,range=19.f+float((key>>15)%46);
        float x=eye.x+std::cos(angle)*range,z=eye.z+std::sin(angle)*range;
        look.strike={x,Surface(w,x,z).y,z};soundDelay_=Vector3Distance(look.strike,eye)/145.f;
    }
    if(w.weatherStrength.storm==0){soundDelay_=-1;boltAge_=1;}
    if(soundDelay_>=0&&(soundDelay_-=dt)<0)thunder=(.57f+.35f*f.storm)*shelter*w.weatherStrength.storm;
    look.flash=w.weatherStrength.storm*(std::max(0.f,1-boltAge_*7)+.77f*std::max(0.f,1-std::abs(boltAge_-.21f)*13));
}
void WeatherEffects::AddReflectionWeights(const Camera3D& camera,float aspect,ReflectionAreas& areas) const {
    Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    float vertical=std::tan(camera.fovy*.5f*DEG2RAD),horizontal=vertical*aspect;
    for(const auto& pool:pools_){
        if(pool.corner.y>=camera.position.y)continue;
        Vector3 delta=Vector3Subtract(Vector3Add(pool.corner,{.5f,0,.5f}),camera.position);
        float depth=Vector3DotProduct(forward,delta);
        if(depth+.72f<=0||std::abs(Vector3DotProduct(right,delta))>(depth+.72f)*horizontal+.72f||
           std::abs(Vector3DotProduct(up,delta))>(depth+.72f)*vertical+.72f)continue;
        float distance=Vector3LengthSqr(delta);
        float wet=0;
        for(int i=0;i<4;++i){
            const float x=pool.corner.x+(i>=2)-camera.position.x;
            const float z=pool.corner.z+(i==1||i==2)-camera.position.z;
            wet=std::max(wet,pool.water[i]*std::clamp((poolRadius_-std::hypot(x,z))/3.f,0.f,1.f));
        }
        if(wet<=.045f)continue;
        const float level=pool.corner.y-.008f;
        auto& area=areas[level];
        area.weight+=wet/(2.f+distance);
        if(area.left<=0&&area.right>=1&&area.bottom<=0&&area.top>=1)continue;
        for(float x:{0.f,1.f})for(float z:{0.f,1.f}){
            Vector3 edge=Vector3Subtract({pool.corner.x+x,level,pool.corner.z+z},camera.position);
            float w=Vector3DotProduct(forward,edge);
            if(w<=.01f){area.CoverFrame();continue;}
            float u=.5f+.5f*Vector3DotProduct(right,edge)/(horizontal*w);
            float v=.5f-.5f*Vector3DotProduct(up,edge)/(vertical*w);
            area.left=std::min(area.left,u);area.right=std::max(area.right,u);
            area.bottom=std::min(area.bottom,v);area.top=std::max(area.top,v);
        }
    }
}
void WeatherEffects::DrawPuddles(Shader shader)const{
    if(pools_.empty())return;
    float radius=float(poolRadius_);
    SetShaderValue(shader,GetShaderLocation(shader,"puddleRadius"),&radius,SHADER_UNIFORM_FLOAT);
    int film=1;SetShaderValue(shader,GetShaderLocation(shader,"film"),&film,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"basinOffset"),&basinOffset_,SHADER_UNIFORM_VEC2);
    // A thin film uses the ground's depth in all subsequent screen-space passes.
    rlDisableDepthMask();
    BeginShaderMode(shader);rlBegin(RL_QUADS);rlNormal3f(0,1,0);
    constexpr int dx[]={0,0,1,1},dz[]={0,1,1,0};
    for(const auto& pool:pools_)for(int i=0;i<4;++i){
        rlTexCoord2f(float(dx[i]),float(dz[i]));
        rlColor4ub(static_cast<unsigned char>(pool.edges),255,255,static_cast<unsigned char>(pool.water[i]*255));
        rlVertex3f(pool.corner.x+dx[i],pool.corner.y,pool.corner.z+dz[i]);
    }
    rlColor4ub(255,255,255,255);
    rlEnd();rlDrawRenderBatchActive();EndShaderMode();
    rlEnableDepthMask();
    film=0;SetShaderValue(shader,GetShaderLocation(shader,"film"),&film,SHADER_UNIFORM_INT);
}
void WeatherEffects::Draw(const Camera3D& cam,Shader shader,Texture2D opaqueDepth,Vector3 fog,Vector2 fogRange)const{
    if(particles_.empty()&&splashes_.empty()&&look.flash<=0&&front_.vortex<.01f)return;
    auto forward=Vector3Normalize(Vector3Subtract(cam.target,cam.position)),right=Vector3Normalize(Vector3CrossProduct(forward,cam.up));
    auto up=Vector3Normalize(Vector3CrossProduct(right,forward));
    float sun=.41f+.59f*std::clamp(solarElevation_,0.f,1.f);
    auto tint=[sun](Color color,unsigned char alpha){
        rlColor4ub(static_cast<unsigned char>(color.r*sun),static_cast<unsigned char>(color.g*sun),
                   static_cast<unsigned char>(color.b*sun),alpha);
    };
    auto uniform=[&](const char* name,const void* value,int type){SetShaderValue(shader,GetShaderLocation(shader,name),value,type);};
    uniform("fogColor",&fog,SHADER_UNIFORM_VEC3);uniform("fogRange",&fogRange,SHADER_UNIFORM_VEC2);
    const Vector2 cameraClip{float(rlGetCullDistanceNear()),float(rlGetCullDistanceFar())};
    uniform("cameraClip",&cameraClip,SHADER_UNIFORM_VEC2);
    uniform("eye",&cam.position,SHADER_UNIFORM_VEC3);
    int volume=0;
    if(front_.vortex>.01f){
        volume=1;
        uniform("volume",&volume,SHADER_UNIFORM_INT);
        uniform("funnel",&funnel_,SHADER_UNIFORM_VEC3);uniform("eye",&cam.position,SHADER_UNIFORM_VEC3);
        uniform("forward",&forward,SHADER_UNIFORM_VEC3);
        float phase=float(std::fmod(clock_,3200.)),day=std::clamp(solarElevation_,0.f,1.f);
        uniform("phase",&phase,SHADER_UNIFORM_FLOAT);uniform("day",&day,SHADER_UNIFORM_FLOAT);
        int sea=waterspout_?1:0;
        float grade=float(front_.grade);
        uniform("waterspout",&sea,SHADER_UNIFORM_INT);uniform("grade",&grade,SHADER_UNIFORM_FLOAT);
        uniform("power",&front_.vortex,SHADER_UNIFORM_FLOAT);uniform("flash",&look.flash,SHADER_UNIFORM_FLOAT);
        uniform("airTint",&look.pigment,SHADER_UNIFORM_VEC3);
        int read=opaqueDepth.id!=0;uniform("readDepth",&read,SHADER_UNIFORM_INT);
        BeginShaderMode(shader);
        if(read)SetShaderValueTexture(shader,GetShaderLocation(shader,"terrainDepth"),opaqueDepth);
        rlDisableDepthTest();rlDisableDepthMask();rlDisableBackfaceCulling();
        float height=40.f+front_.grade*4.f;DrawCube(Vector3Add(funnel_,{0,height*.5f,0}),50,height,50,WHITE);rlDrawRenderBatchActive();
        rlEnableDepthTest();rlEnableBackfaceCulling();rlEnableDepthMask();EndShaderMode();
    }
    volume=0;uniform("volume",&volume,SHADER_UNIFORM_INT);
    BeginShaderMode(shader);rlDisableDepthMask();rlDisableBackfaceCulling();rlBegin(RL_TRIANGLES);
    for(const auto& p:particles_){
        float depth=Vector3DotProduct(Vector3Subtract(p.p,cam.position),forward);
        if(depth<=.25f)continue;
        if(p.snow){
            float width=std::min(.040f*p.size,depth*.0045f);
            tint({225,235,248,255},230);auto r=Vector3Scale(right,width),u=Vector3Scale(up,width*1.15f);
            auto a=Vector3Add(p.p,u),b=Vector3Add(p.p,r),c=Vector3Subtract(p.p,u),d=Vector3Subtract(p.p,r);
            triangle(a,b,c);triangle(c,d,a);
        }else{
            float duration=std::min(.022f,.065f*depth/(-p.v.y));
            auto tail=Vector3Subtract(p.p,Vector3Scale(p.v,duration));
            auto mid=Vector3Lerp(p.p,tail,.27f),side=Vector3Scale(right,std::min(.010f*p.size,depth*.0012f));
            auto left=Vector3Subtract(mid,side),other=Vector3Add(mid,side);
            constexpr Color rain{166,194,216,255};
            tint(rain,43);vertex(p.p);tint(rain,134);vertex(left);vertex(other);
            vertex(other);vertex(left);tint(rain,0);vertex(tail);
        }
    }
    for(auto s:splashes_){
        float t=s.age/.22f,r=.018f+.14f*t*s.scale;
        tint({177,211,235,255},static_cast<unsigned char>(155*(1-t)));
        for(int i=0;i<5;++i){float a=i*2*PI/5+s.p.x;Vector3 d{std::cos(a),0,std::sin(a)};
            Vector3 tip=Vector3Add(s.p,Vector3Scale(d,r));tip.y+=.12f*std::sin(PI*t);
            ribbon(tip,Vector3Subtract(tip,{d.x*.022f,.028f,d.z*.022f}),right,.011f);}
    }
    if(look.flash>0){
        Vector3 prev=look.strike;rlColor4ub(245,245,255,static_cast<unsigned char>(200*look.flash));
        for(int i=1;i<=24;++i){
            auto h=Hash(i,1,boltSeed_);Vector3 q=Vector3Add(look.strike,{i*.32f+(int(h&255)-128)*.013f,i*2.2f,(int((h>>8)&255)-128)*.016f});
            ribbon(prev,q,right,.10f+.06f*look.flash);
            if(i%5==0){auto mid=Vector3Add(q,{3.f,-2.6f,1.7f});ribbon(q,mid,right,.058f);ribbon(mid,Vector3Add(mid,{1.f,-3.8f,-.8f}),right,.032f);}
            prev=q;
        }
    }
    rlEnd();rlDrawRenderBatchActive();rlEnableBackfaceCulling();rlEnableDepthMask();EndShaderMode();
}
}
