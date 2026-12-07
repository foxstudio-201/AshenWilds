#include "world/Overworld263.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace wilds {
namespace {
struct IslandBiome {
    const char* name;
    Region region;
    Habitat habitat;
    Block rock;
};
constexpr IslandBiome biomes[]{
    {"Cloud meadows",Region::Meadow,Habitat::Meadow,Block::Stone},
    {"Mistwood isles",Region::Woodland,Habitat::Forest,Shale},
    {"Sky pine groves",Region::Woodland,Habitat::Taiga,Basalt},
    {"Hanging gardens",Region::Woodland,Habitat::Jungle,Block::Stone},
    {"Windswept crags",Region::Highland,Habitat::Rocky,Shale}
};
struct Island {
    int x,z,level,rx,rz,dx,dz,biome;
    double phase,width;
    bool wet,tributary,lake;
    double river(int u) const {
        return rz*(.14*std::sin(u*3.4/rx+phase)+.09*std::sin(u*6.4/rx-phase));
    }
    double inland(int u,int v) const {
        const double a=double(u)/rx,b=double(v)/rz;
        return 1.-a*a-b*b+.11*std::sin(b*5.+phase)+.08*std::sin(a*5.-b*3.+phase)
            +.07*std::sin(a*8.+b*3.-phase);
    }
    int sourceU() const {return lake?0:-rx/2;}
    int forkStart() const {return int(std::ceil(-rx*.58));}
    double forkCenter(int u) const {return river(u)+(.24-double(u)/rx)*rz*.72;}
    double creekWidth(int u) const {
        // A broad headwater pool narrows into a stream and widens at the lip.
        const double p=double(u-sourceU())/std::max(2.,rx*.15);
        return width*(1.+1.6*std::exp(-p*p)+.23*std::clamp(double(u)/rx,0.,1.));
    }
    double riverDistance(int u,int v) const {
        if(lake)return (std::hypot(u/(rx*.39),(v-river(u))/(rz*.36))-1.)*width*2.;
        double d=std::abs(v-river(u))-creekWidth(u);
        if(u<sourceU())d=std::max(d,sourceU()-u-creekWidth(u));
        if(tributary && u>=forkStart() && u<rx*.24){
            d=std::min(d,std::abs(v-forkCenter(u))-std::max(.85,width*.52));
        }
        return d;
    }
    int waterY(int u) const {return lake?level:level-int(std::floor(std::clamp(double(u-sourceU())/rx,0.,1.65)*2.));}
};
struct Spill {int col,top;};

enum class Underside { Needles, BrokenShelves, SawtoothRidge };

struct Crag {
    double u,v,axisX,axisZ,length,width,lean,height;
    double depth(double x,double z) const {
        const double along=((x-u)*axisX+(z-v)*axisZ)/length;
        const double across=std::abs((z-v)*axisX-(x-u)*axisZ)/width;
        // Move the tip sideways within its base. The unequal facets still meet
        // at one point, even when a steep spire spans two terrain chunks.
        const double end=along>lean?(along-lean)/(1.-lean):(lean-along)/(1.+lean);
        const double edge=std::max({end,across,.73*(end+across)});
        return height*std::max(0.,1.-edge);
    }
};

struct IslandRock {
    Underside shape;
    double axisX,axisZ,scale,phase;
    std::array<Crag,9> crags;
    int count;

    IslandRock(const Island& island,uint32_t seed){
        // Generate the same joints in every chunk touching this island.
        const auto key=Hash(island.x,island.z,seed);
        auto fraction=[&](int i,int channel){return (Hash(i,channel,key)>>8)/16777216.;};
        shape=Underside(key%3);
        phase=6.2831853*fraction(0,0);
        axisX=std::cos(phase);axisZ=std::sin(phase);
        scale=std::sqrt(double(island.rx)*island.rz);
        count=std::clamp(3+int(scale/9)+int(key%3),3,int(crags.size()));
        for(int i=0;i<count;++i){
            const double angle=phase+2.39996323*i+.42*(fraction(i,1)-.5);
            const double radius=i==0?.28+.15*fraction(i,2):.50+.32*fraction(i,2);
            const double axis=shape==Underside::SawtoothRidge?phase+.44*(fraction(i,3)-.5):angle+.8*fraction(i,3);
            const double reach=scale*(.29+.21*fraction(i,4));
            double width=scale*(.18+.11*fraction(i,5));
            double height=(4.+scale*(.46+.37*fraction(i,6)))*(i==0?1.32:1.);
            if(shape==Underside::BrokenShelves){width*=1.48;height*=.79;}
            if(shape==Underside::SawtoothRidge)width*=.75;
            crags[i]={island.rx*radius*std::cos(angle),island.rz*radius*std::sin(angle),
                      std::cos(axis),std::sin(axis),reach,width,.88*fraction(i,7)-.44,height};
        }
    }
    int depth(int u,int v,double inland) const {
        const double along=(u*axisX+v*axisZ)/scale,across=(v*axisX-u*axisZ)/scale;
        const double warp=.09*std::sin(5.*across+phase)+.055*std::sin(9.*along-phase);
        const double fault=across+.35*along+warp;
        const double rib=std::max(0.,1.-1.45*std::abs(along-.18)-1.15*std::abs(fault+.21));
        const double shelf=std::clamp(.36+fault*1.65,0.,1.);
        double base=scale*(.05+.22*rib+.13*shelf);
        if(shape==Underside::BrokenShelves)
            base=scale*(.06+.10*std::floor(4.*shelf)+.12*rib);
        else if(shape==Underside::SawtoothRidge)
            base+=scale*.19*std::max(0.,1.-4.*std::abs(fault));
        // Two scales of fractures leave small chips on the faces. Most of the
        // silhouette comes from the tilted ledges and off-centre stone spurs.
        const double fracture=std::abs(std::sin(.24*u+.12*v+phase)+.58*std::sin(.21*v-.10*u-phase));
        const double chip=std::abs(std::sin(u*.73+v*.29)*std::cos(v*.48+phase));
        double spur=0.;
        for(int i=0;i<count;++i)spur=std::max(spur,crags[i].depth(u,v));
        const double rim=std::clamp(inland*4.,0.,1.);
        return 2+int((base+spur)*(.22+.78*rim)+fracture*(1.+.045*scale)+1.45*chip);
    }
};

void raster(TerrainChunk263& chunk,const Island& island,uint32_t seed,std::vector<Spill>& spills){
    const int ox=chunk.cx*16,oz=chunk.cz*16;
    const int extentX=(island.dx?island.rx:island.rz)*1.2+3;
    const int extentZ=(island.dx?island.rz:island.rx)*1.2+3;
    if(island.x+extentX<ox||island.x-extentX>ox+15||island.z+extentZ<oz||island.z-extentZ>oz+15)return;
    const auto& biome=biomes[island.biome];
    const IslandRock underside(island,seed);
    for(int z=std::max(0,island.z-extentZ-oz);z<=std::min(15,island.z+extentZ-oz);++z)
    for(int x=std::max(0,island.x-extentX-ox);x<=std::min(15,island.x+extentX-ox);++x){
        const int gx=ox+x-island.x,gz=oz+z-island.z,col=z*16+x;
        const int u=gx*island.dx+gz*island.dz,v=-gx*island.dz+gz*island.dx;
        const double inland=island.inland(u,v);
        const int water=island.waterY(u);
        if(inland<=0.){
            if(island.wet && !island.lake && u>island.rx/2 && island.inland(u-1,v)>0. && island.riverDistance(u-1,v)<=0.)
                spills.push_back({col,island.waterY(u-1)});
            continue;
        }
        chunk.floating=true;
        const double hills=std::sin(.09*u+island.phase)+.65*std::sin(.13*v+.04*u)+.45*std::cos(.16*v-island.phase);
        const double relief=3.+std::max(0.,inland)*(island.rx*.10+2.)+2.2*hills;
        const double bank=island.wet?island.riverDistance(u,v):100.;
        const int bed=bank<=0.?1+int(-bank>2.8):0;
        const int top=water+int(std::floor(std::lerp(-double(bed),std::max(1.,relief),std::clamp(bank/4.,0.,1.))));
        const int bottom=std::min(top-2,island.level-underside.depth(u,v,inland));
        for(int y=bottom;y<=top;++y){
            Block rock=biome.rock;
            if(y==top)rock=bed?RiverClay:biome.habitat==Habitat::Rocky&&hills>.35?Shale:Block::Grass;
            else if(y>top-3)rock=Block::Soil;
            else if(y>bottom+3&&((y-bottom)/6)%3!=0)rock=Block::Stone;
            chunk.blocks[(y+64)*256+col]=rock;
        }
        for(int y=top+1;y<=water;++y){
            auto& block=chunk.blocks[(y+64)*256+col];
            if(block==Block::Air)block=Block::Water;
        }
        if(top<water&&!island.lake){
            const double turn=(island.river(u+1)-island.river(u-1))*.5;
            const float speed=float(.65/std::hypot(1.,turn));
            chunk.streams.push_back({col,top+1,water,{float(island.dx-turn*island.dz)*speed,0,
                                                       float(island.dz+turn*island.dx)*speed}});
        }
        const bool head=u==island.sourceU()&&v==int(std::round(island.river(u)));
        const bool forkHead=island.tributary&&u==island.forkStart()&&v==int(std::round(island.forkCenter(u)));
        if(island.wet&&(head||forkHead))
            chunk.springs.push_back({ox+x,water,oz+z});
        auto& surface=chunk.columns[col];
        if(top>surface.height){
            surface.height=short(top);surface.region=biome.region;surface.habitat=biome.habitat;surface.biomeName=biome.name;
        }
        if(x%4==2 && z%4==2){
            for(int y=std::max(-64,bottom-5);y<=std::min(319,top+18);++y)
                chunk.biomeNames[((y+64)/4*4+z/4)*4+x/4]=biome.name;
        }
    }
}
}

void GenerateSkyIslands(TerrainChunk263& chunk,int64_t worldSeed,bool overlay,const std::function<int(int,int)>& ground,bool varied){
    const int spacing=overlay?640:212;
    const auto seed=uint64_t(worldSeed);
    const uint32_t salt=Hash(int(seed>>32),int(uint32_t(seed)),0xb51079u);
    const int cx=int(std::floor(double(chunk.cx*16)/spacing)),cz=int(std::floor(double(chunk.cz*16)/spacing));
    chunk.blocks.resize(384*256,Block::Air);chunk.biomeNames.resize(96*16,"Open sky");
    if(!overlay)for(auto& c:chunk.columns){c.height=-65;c.habitat=Habitat::Barren;c.biomeName="Open sky";}
    std::vector<Spill> spills;
    for(int j=cz-1;j<=cz+1;++j)for(int i=cx-1;i<=cx+1;++i){
        const auto h=Hash(i,j,salt),shape=Hash(i,j,salt^0x613ba1u);
        if(overlay&&h%3!=0)continue;
        const bool home=!overlay&&i==0&&j==0;
        const int offset=overlay?160:64,jitter=overlay?280:80;
        const int x=home?77:i*spacing+offset+int(h%jitter),z=home?90:j*spacing+offset+int((h>>12)%jitter);
        const int dir=home?0:int(h>>30),dx=dir==0?1:dir==2?-1:0,dz=dir==1?1:dir==3?-1:0;
        int rx=home?48:overlay?22+int(shape%23):26+int(shape%33),rz=home?36:18+int((shape>>9)%(overlay?20:27));
        int level=home?174:overlay?265+int((h>>17)%19):148+int((h>>17)%47);
        if(varied&&!home){
            const auto size=Hash(i,j,salt^0xbd21603u),alt=Hash(i,j,salt^0x5c7120du);
            const int scale=10+int(size%64);
            rx=scale;rz=std::max(7,scale*(52+int((size>>12)%45))/100);
            level=(overlay?140:145)+int(alt%(overlay?145:124));
        }
        if(overlay&&(std::abs(chunk.cx*16+8-x)>rx+rz+90||std::abs(chunk.cz*16+8-z)>rx+rz+90))continue;
        if(overlay&&ground){
            bool clear=true;
            for(int b=-1;b<=1;++b)for(int a=-1;a<=1;++a)
                if(ground(x+a*(rx+20),z+b*(rz+20))>level-std::max(rx,rz)*1.4-36)clear=false;
            if(!clear)continue;
        }
        const bool wet=home||shape%5!=0;
        const int kind=home?1:int((h>>4)%5);
        const double phase=(shape%1000)*.0062831853,width=home?2.6:1.+((shape>>21)%13)*.28;
        auto island=[&](int u,int v,int y,int a,int b,int biome,double phi,double w,bool stream,bool fork,bool lake=false){
            return Island{x+dx*u-dz*v,z+dz*u+dx*v,y,a,b,dx,dz,biome,phi,w,stream,fork,lake};
        };
        const auto main=island(0,0,level,rx,rz,kind,phase,width,wet,true);
        // Lower terraces occupy the plunge zone of the island above. Their outlets
        // are further downstream, so a single channel can fall several times.
        const int middle=rx+9,mr=18+int((shape>>13)%15),lower=level-42-int(h%8);
        if(!overlay&&(home||h%3!=0)){
            auto terrace=island(middle,0,lower,mr,18+int(h%9),(kind+1)%5,phase*.6,width*.88,wet,false);
            const int offset=int(std::round(main.river(rx)-terrace.river(rx-middle)));
            terrace.x-=dz*offset;terrace.z+=dx*offset;
            if(home||shape%3==0){
                auto shelf=island(middle+mr+5,offset,lower-29,15,18,(kind+2)%5,phase+1.,1.4,wet,false);
                const int mouth=int(std::round(terrace.river(mr)-shelf.river(-5)));
                shelf.x-=dz*mouth;shelf.z+=dx*mouth;
                raster(chunk,shelf,salt,spills);
            }
            raster(chunk,terrace,salt,spills);
        }
        raster(chunk,main,salt,spills);
        const int count=overlay?int(shape%3):2+int(shape%4);
        for(int k=0;k<count;++k){
            const auto n=Hash(i,j,salt+397u*(k+1));
            const int side=k%2?-1:1;
            raster(chunk,island(int(n%91)-45,side*(rz+20+int((n>>8)%27)),level+int((n>>16)%(varied?49:overlay?25:69))-30,
                   6+int((n>>14)%16),6+int((n>>22)%13),int(n%5),phase+k,1.1,n%5==0,false,n%5==0),salt,spills);
        }
    }
    for(auto spill:spills){
        int y=spill.top;
        for(;y>=-64;--y){
            auto& block=chunk.blocks[(y+64)*256+spill.col];
            if(block!=Block::Air)break;
            block=Block::Water;
        }
        if(y<spill.top)chunk.streams.push_back({spill.col,y+1,spill.top,{0,-2.4f,0}});
    }
    std::sort(chunk.streams.begin(),chunk.streams.end(),[](const auto& a,const auto& b){return a.column<b.column;});
}
}
