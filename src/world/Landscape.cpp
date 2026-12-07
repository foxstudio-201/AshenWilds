#include "world/Landscape.h"
#include "world/StreamPlanner.h"
#include <bit>
#include <limits>
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace wilds {
int LandscapeLift(int x,int z,int ground,int64_t seed){
    if(ground<67||ground>245)return 0;
    constexpr int spacing=512;
    const int gx=int(std::floor(double(x)/spacing)),gz=int(std::floor(double(z)/spacing));
    int lift=0;
    const uint32_t salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^0x57ab39e1u;
    for(int j=gz-1;j<=gz+1;++j)for(int i=gx-1;i<=gx+1;++i){
        const auto h=Hash(i,j,salt);
        if(h%3!=0)continue;
        const float dx=(x-(i*spacing+96+int(h%280)))/float(96+((h>>9)%90));
        const float dz=(z-(j*spacing+96+int((h>>17)%280)))/float(85+((h>>23)%90));
        const float rim=1.f-std::pow(std::abs(dx),4.f)-std::pow(std::abs(dz),4.f)
                        +.08f*std::sin(x*.061f+z*.027f)+.05f*std::sin(z*.11f-x*.03f);
        if(rim<=0)continue;
        const int terraces=3+int((h>>13)%4),rise=9+int((h>>6)%7);
        const float shelf=std::clamp(rim*1.25f,0.f,1.f);
        lift=std::max(lift,std::min(245-ground,int(std::floor(shelf*terraces))*rise));
    }
    return lift;
}

RiverBasin::RiverBasin(int ox,int oz,int64_t seed,const std::function<int(int,int)>& height,
                       const std::function<bool(int,int,int)>& outlet){
    nodes_.reserve(Width*Width);
    using Visit=std::pair<int,int>;
    std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> open;
    std::vector<unsigned char> visited(Width*Width);
    std::vector<int> order;
    const uint32_t salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^0x89bed971u;
    for(int z=0;z<Width;++z)for(int x=0;x<Width;++x){
        const auto h=Hash(ox/Step+x,oz/Step+z,salt);
        const int wx=ox+x*Step+(x&&x<Width-1?int(h%13)-6:0);
        const int wz=oz+z*Step+(z&&z<Width-1?int((h>>12)%13)-6:0);
        const int ground=height(wx,wz),index=int(nodes_.size());
        nodes_.push_back({wx,wz,ground,std::max(62,ground-1)});
        if(ground<=62&&(!outlet||outlet(wx,wz,ground))){open.push({62,index});visited[index]=1;}
    }
    // Landlocked catchments keep their native lakes. Their boundary cannot
    // manufacture a sea outlet or send a river uphill into another region.
    if(open.empty())return;
    while(!open.empty()){
        const auto [level,index]=open.top();open.pop();
        order.push_back(index);
        const int x=index%Width,z=index/Width;
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
            if((!i&&!j)||x+i<0||x+i>=Width||z+j<0||z+j>=Width)continue;
            const int next=(z+j)*Width+x+i;
            const bool boundary=x+i==0||x+i==Width-1||z+j==0||z+j==Width-1;
            if(boundary&&nodes_[next].ground>62)continue;
            if(visited[next])continue;
            visited[next]=1;
            auto& node=nodes_[next];
            node.water=std::max(level,node.water);
            node.parent=index;
            open.push({node.water,next});
        }
    }
    for(auto it=order.rbegin();it!=order.rend();++it){
        const auto& node=nodes_[*it];
        if(node.parent>=0)nodes_[node.parent].catchment+=node.catchment;
    }
    auto channel=[&](int i){const auto& n=nodes_[i];return n.parent>=0&&n.ground>62&&n.catchment>=4;};
    std::vector<unsigned char> upstream(nodes_.size());
    for(int i=0;i<int(nodes_.size());++i)if(channel(i))upstream[nodes_[i].parent]=1;
    for(int i=0;i<int(nodes_.size());++i){
        if(!channel(i))continue;
        const auto& a=nodes_[i];const auto& b=nodes_[a.parent];
        const float width=std::clamp(.85f+std::sqrt(float(a.catchment))*.52f,1.5f,16.f);
        const int index=int(segments_.size());
        segments_.push_back({i,a.parent,width,!upstream[i]});
        const int margin=int(std::ceil(width))+49;
        const int x0=int(std::floor(double(std::min(a.x,b.x)-margin)/16));
        const int x1=int(std::floor(double(std::max(a.x,b.x)+margin)/16));
        const int z0=int(std::floor(double(std::min(a.z,b.z)-margin)/16));
        const int z1=int(std::floor(double(std::max(a.z,b.z)+margin)/16));
        for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)buckets_[{x,z}].push_back(index);
    }
}

std::optional<RiverBasin::Surface> RiverBasin::Sample(int wx,int wz,int ground)const{
    std::optional<Surface> lake;
    const int localX=wx-nodes_.front().x,localZ=wz-nodes_.front().z;
    if(localX>=Step&&localX<Span-Step&&localZ>=Step&&localZ<Span-Step){
        const int x=localX/Step,z=localZ/Step;
        int level=319;
        bool flooded=false,drained=true;
        for(int j=0;j<2;++j)for(int i=0;i<2;++i){
            const auto& node=nodes_[(z+j)*Width+x+i];
            level=std::min(level,node.water);
            flooded|=node.water>node.ground+3;
            drained&=node.parent>=0||node.ground<=62;
        }
        if(drained&&flooded&&level>62&&level>ground+2)lake=Surface{ground,level,{0,0,0},false};
    }
    auto bucket=buckets_.find({int(std::floor(double(wx)/16)),int(std::floor(double(wz)/16))});
    if(bucket==buckets_.end())return lake;
    float best=std::numeric_limits<float>::max(),chosenT=0;
    const Segment* chosen=nullptr;
    for(int index:bucket->second){
        const auto& segment=segments_[index];
        const auto& a=nodes_[segment.from];const auto& b=nodes_[segment.to];
        const float dx=float(b.x-a.x),dz=float(b.z-a.z);
        const float t=std::clamp(((wx-a.x)*dx+(wz-a.z)*dz)/(dx*dx+dz*dz),0.f,1.f);
        const float distance=std::hypot(wx-a.x-dx*t,wz-a.z-dz*t)-segment.width;
        if(distance<best){best=distance;chosen=&segment;chosenT=t;}
    }
    if(!chosen||best>48)return lake;
    if(lake&&best>0)return lake;
    const auto& a=nodes_[chosen->from];const auto& b=nodes_[chosen->to];
    const float length=std::hypot(float(b.x-a.x),float(b.z-a.z));
    auto level=[&](float t){
        if(a.water-b.water>12)t=std::clamp((t-.55f)/(3.f/length),0.f,1.f);
        return int(std::floor(std::lerp(float(a.water),float(b.water),t)));
    };
    const int water=level(chosenT),next=level(std::min(1.f,chosenT+1.f/length));
    const float bankReach=std::clamp(10.f+std::max(0,ground-water)*.3f,10.f,48.f);
    if(best>bankReach)return lake;
    if(ground<62&&water==62&&best>0)return lake;
    const int depth=2+int(chosen->width>=4)+int(chosen->width>=9);
    const int bed=std::min(water-depth,next-depth);
    const float bank=std::clamp(best/bankReach,0.f,1.f);
    const float blend=bank*bank*(3-2*bank);
    const int top=lake&&water==lake->water?std::min(ground,bed):int(std::lround(std::lerp(float(bed),float(ground),blend)));
    const float speed=.35f+chosen->width*.07f+std::min(1.5f,float(a.water-b.water)/length);
    return Surface{top,best<=0?water:top,
        {(b.x-a.x)/length*speed,-std::min(5.f,float(water-next))*speed,(b.z-a.z)/length*speed},
        best<=0&&chosen->source&&chosenT<1.f/length&&std::hypot(float(wx-a.x),float(wz-a.z))<.8f};
}
template<class Network>
static void carveNetwork(TerrainChunk263& chunk,const Network& network,const std::array<short,256>* heights=nullptr){
    for(int z=0;z<16;++z)for(int x=0;x<16;++x){
        const int wx=chunk.cx*16+x,wz=chunk.cz*16+z,col=z*16+x;
        int ground=heights?(*heights)[col]:319;
        if(!heights)while(ground> -64&&!IsSolid(chunk.At(x,ground,z)))--ground;
        auto surface=network.Sample(wx,wz,ground);
        if(!surface)continue;
        const int top=surface->ground,water=surface->water;
        // The banks also fill depressed ground, so an elevated stream has a
        // continuous river bed instead of a strip of water suspended in air.
        for(int y=std::min(top,ground)-3;y<=std::max(ground,water+1);++y){
            if(y< -63||y>319)continue;
            auto& block=chunk.blocks[(y+64)*256+col];
            if(y>top)block=y<=water?Block::Water:Block::Air;
            else if(y==top)block=water>top?RiverClay:Block::Grass;
            else if(y>top-3)block=Block::Soil;
            else if(y>ground)block=Block::Stone;
        }
        if(water>top){
            chunk.streams.push_back({col,top+1,water,surface->velocity});
            if(surface->spring)chunk.springs.push_back({wx,water,wz});
        }
    }
}

void FitStreamToSurface(int* plan,int ground,int surface,int landscape){
    if(plan[0]==std::numeric_limits<int>::min())return;
    if(landscape>=5&&plan[0]>=ground&&plan[1]<=plan[0]){
        plan[0]=std::numeric_limits<int>::min();
        return;
    }
    // Flooded valleys already have a receiving water level. Preserve its bed
    // and shoreline where a reach empties into a lake or native ocean.
    if(surface>ground){
        if(plan[1]<=plan[0]){plan[0]=std::numeric_limits<int>::min();return;}
        plan[0]=std::min(plan[0],ground);
        plan[1]=surface;
    }else if(landscape==4 && plan[1]>plan[0] && (plan[2]||plan[3])){
        const int depth=plan[1]-plan[0];
        plan[1]=std::min(plan[1],ground);
        plan[0]=std::min(plan[0],plan[1]-depth);
    }
}
void RasterStreams(TerrainChunk263& chunk,const StreamPlanner& planner,int landscape){
    struct Columns {
        std::array<int,256*5> values{};
        std::optional<RiverBasin::Surface> Sample(int x,int z,int) const{
            const int* p=&values[5*((z&15)*16+(x&15))];
            if(p[0]==std::numeric_limits<int>::min())return std::nullopt;
            return RiverBasin::Surface{p[0],p[1],{std::bit_cast<float>(p[2]),0.f,std::bit_cast<float>(p[3])},p[4]!=0};
        }
    } columns;
    std::array<short,256> ground{},surface{};
    for(int z=0;z<16;++z)for(int x=0;x<16;++x){
        int y=319;
        while(y> -64&&!IsSolid(chunk.At(x,y,z)))--y;
        const int i=z*16+x;
        ground[i]=short(y);columns.values[5*i]=y;
        while(landscape>=4&&y<319&&chunk.At(x,y+1,z)==Block::Water)++y;
        surface[i]=short(y);
    }
    planner.Columns(chunk.cx*16,chunk.cz*16,16,1,columns.values.data());
    if(landscape>=4)for(size_t i=0;i<ground.size();++i)FitStreamToSurface(&columns.values[5*i],ground[i],surface[i],landscape);
    carveNetwork(chunk,columns,&ground);
}
void RiverBasin::Raster(TerrainChunk263& chunk)const{carveNetwork(chunk,*this);}
void StreamPlate::Raster(TerrainChunk263& chunk)const{carveNetwork(chunk,*this);}

StreamPlate::StreamPlate(int tileX,int tileZ,int64_t seed,const std::function<int(int,int)>& height){
    // Stable seed points on a jittered lattice. A halo supplies the same downstream
    // links and contributing headwaters to both owners of a plate boundary.
    constexpr int spacing=128,side=Span/spacing,halo=7,n=side+2*halo;
    struct Junction {int x,z,y,next=-1;float discharge=0;bool head=false;};
    std::array<Junction,n*n> points{};
    const auto salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^0x9b84ae13u;
    for(int z=0;z<n;++z)for(int x=0;x<n;++x){
        int gx=tileX*side+x-halo,gz=tileZ*side+z-halo;
        auto h=Hash(gx,gz,salt);
        int wx=gx*spacing+8+int(h%113),wz=gz*spacing+8+int((h>>12)%113);
        int y=height(wx,wz);
        points[z*n+x]={wx,wz,y,-1,0,y>64 && Hash(gx,gz,salt^0x1271u)%6==0};
    }
    for(int z=1;z<n-1;++z)for(int x=1;x<n-1;++x){
        auto& a=points[z*n+x];if(a.y<=62)continue;
        float best=0;
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
            const int to=(z+j)*n+x+i;const auto& b=points[to];
            if(b.y>=a.y)continue;
            const float slope=(a.y-b.y)/std::hypot(float(b.x-a.x),float(b.z-a.z));
            if(slope>best){best=slope;a.next=to;}
        }
    }
    // A four-link catchment controls the bankfull width. Older tributaries retain a
    // base flow: every reach draining a higher neighbour continues to its outlet.
    for(int k=0;k<n*n;++k)if(points[k].head){
        int j=k;
        for(int step=0;step<=4&&j>=0;++step){points[j].discharge+=1.f;j=points[j].next;}
    }
    for(int z=halo-2;z<halo+side+2;++z)for(int x=halo-2;x<halo+side+2;++x){
        const auto& a=points[z*n+x];if(a.y<=62)continue;
        bool valley=false;
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
            const auto& b=points[(z+j)*n+x+i];valley|=b.next==z*n+x;
        }
        if(!a.discharge&&!valley)continue;
        const float water=float(std::max(62,a.y-2));
        const float width=std::min(16.f,2.4f+2.3f*std::sqrt(a.discharge));
        if(a.next<0){pools_.push_back({float(a.x),float(a.z),width*2.5f,int(water)});continue;}
        const auto& b=points[a.next];
        const float ex=float(b.x-a.x),ez=float(b.z-a.z),length=std::hypot(ex,ez);
        const float slope=(a.y-b.y)/length;
        const auto noise=Hash(a.x,a.z,salt);
        const float amp=length*(.035f+.09f*((noise&255)/255.f))/(1.f+3.f*slope);
        float lastX=float(a.x),lastZ=float(a.z),lastLevel=water;
        const float end=float(std::max(62,b.y-2));
        for(int k=1;k<=12;++k){
            float t=k/12.f;
            float bend=std::sin(3.14159265f*t)*std::sin(6.2831853f*t+float(noise%628)*.01f)*amp;
            float px=a.x+ex*t-ez/length*bend,pz=a.z+ez*t+ex/length*bend;
            float fall=slope>.22f?std::clamp((t-.48f)*6.f,0.f,1.f):t;
            float level=std::lerp(water,end,fall);
            float r=width*(1.f-.22f*std::min(1.f,slope));
            int idx=int(reaches_.size());
            reaches_.push_back({lastX,lastZ,px,pz,lastLevel,level,r,1.25f+.42f*r,a.head&&k==1});
            const float margin=r*2.f+3.f;
            for(int iz=int(std::floor((std::min(lastZ,pz)-margin)/16));iz<=int(std::floor((std::max(lastZ,pz)+margin)/16));++iz)
            for(int ix=int(std::floor((std::min(lastX,px)-margin)/16));ix<=int(std::floor((std::max(lastX,px)+margin)/16));++ix)
                buckets_[{ix,iz}].push_back(idx);
            lastX=px;lastZ=pz;lastLevel=level;
        }
    }
}
std::optional<RiverBasin::Surface> StreamPlate::Sample(int x,int z,int ground)const{
    using Surface=RiverBasin::Surface;
    std::optional<Surface> result;
    for(auto& pool:pools_){
        float t=std::hypot(x-pool.x,z-pool.z)/pool.radius;
        if(t>=1.45f)continue;
        int bed=int(std::floor(pool.level-1.-3.*(1.-std::min(1.f,t*t))));
        int top=int(std::lerp(float(bed),float(ground),std::clamp((t-1.f)/.45f,0.f,1.f)));
        result=Surface{top,t<=1?pool.level:top,{},false};
    }
    auto it=buckets_.find({int(std::floor(x/16.)),int(std::floor(z/16.))});
    if(it==buckets_.end())return result;
    float best=2.f;
    for(int index:it->second){
        const auto& r=reaches_[index];
        const float dx=r.ex-r.x,dz=r.ez-r.z,len=std::hypot(dx,dz);
        const float t=std::clamp(((x-r.x)*dx+(z-r.z)*dz)/(len*len),0.f,1.f);
        const float u=std::hypot(x-r.x-t*dx,z-r.z-t*dz)/r.width;
        if(u>=best)continue;
        const int water=int(std::floor(std::lerp(r.start,r.end,t)));
        if(ground<62&&water==62&&u>1.f)continue;
        const float inset=1.f+r.depth*(1.f-std::min(1.f,u*u));
        float bank=std::clamp(u-1.f,0.f,1.f);bank=bank*bank*(3.f-2.f*bank);
        int bed=int(std::floor(std::lerp(water-inset,float(ground),bank)));
        if(result&&u>1.f&&result->water>result->ground)continue;
        float speed=.55f+std::min(1.5f,(r.start-r.end)/len);
        result=Surface{bed,u<=1.f?water:bed,{speed*dx/len,(r.end-r.start)/len*speed,speed*dz/len},
            r.source&&std::hypot(x-r.x,z-r.z)<.8f};
        best=u;
    }
    return result;
}
}
