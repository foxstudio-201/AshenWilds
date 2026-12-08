#include "world/Overworld263.h"
#include "world/Ecology.h"
#include "world/Landscape.h"
#include "world/StreamPlanner.h"
#include <cctype>
#include "mccuda/terrain.h"
#include <algorithm>
#include <cmath>
#include <future>
#include <mutex>
#include <list>
#include <thread>
#include <condition_variable>

namespace wilds {
namespace {
Block material(const mcc::BlockInfo& block){
    const std::string_view raw=block.name;
    const auto n=raw.substr(0,raw.find('['));
    if(block.air)return Block::Air;
    if(block.water)return Block::Water;
    if(block.lava)return TerrainLava;
    if(n.find("bedrock")!=n.npos)return Block::Bedrock;
    if(n.find("_ore")!=n.npos||n.find("raw_")!=n.npos){
        if(n.find("coal")!=n.npos)return MineralBlock(CoalIndex);
        if(n.find("copper")!=n.npos)return MineralBlock(0);
        if(n.find("iron")!=n.npos)return MineralBlock(1);
        return n.find("deepslate")!=n.npos?Block::Deep:Block::Stone;
    }
    if(n.find("deepslate")!=n.npos)return Block::Deep;
    if(n.ends_with(":blue_ice"))return BlueIce;
    if(n.ends_with(":packed_ice"))return PackedIce;
    if(n.ends_with(":ice")||n.ends_with(":frosted_ice"))return FragileIce;
    if(n.find("snow")!=n.npos)return Block::Snow;
    if(n.find("red_sandstone")!=n.npos)return RedSandstone;
    if(n.find("sandstone")!=n.npos)return Sandstone;
    if(n.ends_with(":clay"))return RiverClay;
    if(n.ends_with(":basalt")||n.ends_with(":smooth_basalt"))return Basalt;
    if(n.ends_with(":tuff"))return Shale;
    if(n.find("sand")!=n.npos)return Block::Sand;
    if(n.find("gravel")!=n.npos)return Block::Gravel;
    if(n.find("mud")!=n.npos)return Block::Mud;
    if(n.find("grass_block")!=n.npos||n.find("mycelium")!=n.npos||n.find("podzol")!=n.npos)return Block::Grass;
    if(n.find("dirt")!=n.npos||n.find("terracotta")!=n.npos)return Block::Soil;
    return Block::Stone;
}
Region region(const std::string& n){
    if(n.find("ocean")!=n.npos||n.find("beach")!=n.npos||n.find("river")!=n.npos||n.find("shore")!=n.npos)return Region::Shore;
    if(n.find("snow")!=n.npos||n.find("frozen")!=n.npos||n.find("peaks")!=n.npos)return Region::Alpine;
    if(n.find("forest")!=n.npos||n.find("jungle")!=n.npos||n.find("taiga")!=n.npos||n.find("grove")!=n.npos)return Region::Woodland;
    if(n.find("windswept")!=n.npos||n.find("plateau")!=n.npos||n.find("slopes")!=n.npos)return Region::Highland;
    return Region::Meadow;
}
int glacialColumn(TerrainChunk263& chunk,int x,int z,int ground,std::string_view biome,uint32_t seed,bool stream){
    const bool sea=biome.find("frozen ocean")!=biome.npos||biome.find("Frozen ocean")!=biome.npos;
    const bool spires=!stream&&(biome=="Ice spikes"||biome=="Frozen peaks");
    if(!sea&&!spires)return ground;
    int highest=ground;
    const int wx=chunk.cx*16+x,wz=chunk.cz*16+z;
    auto write=[&](int y,Block b){
        if(y<=-64||y>319)return;
        auto& cell=chunk.blocks[(y+64)*256+z*16+x];
        if(cell==Block::Air||cell==Block::Water||IsIce(cell)){cell=b;highest=std::max(highest,y);}
    };
    const int grid=sea?30:24;
    const int gx=int(std::floor(double(wx)/grid)),gz=int(std::floor(double(wz)/grid));
    for(int j=gz-1;j<=gz+1;++j)for(int i=gx-1;i<=gx+1;++i){
        auto h=Hash(i,j,seed^0x94b0f63du);
        if((h&3)==0)continue;
        double dx=wx-(i*grid+4+int((h>>4)%unsigned(grid-8)));
        double dz=wz-(j*grid+4+int((h>>12)%unsigned(grid-8)));
        if(std::abs(dx)>17||std::abs(dz)>17)continue;
        if(sea){
            const float radius=3.f+((h>>20)&7),aspect=.53f+.06f*((h>>27)&7);
            double radial=std::hypot(dx,dz/aspect)/radius;
            if(radial>=1.)continue;
            int cap=(h%7==0?-3:0)+int((1-radial)*(2+((h>>18)%5)));
            int keel=std::max(1,int((1-radial)*(3+((h>>14)%9))));
            for(int y=62+std::min(-keel,cap);y<=62+cap;++y)
                write(y,radial>.76?FragileIce:y<60?BlueIce:PackedIce);
        }else{
            const int height=6+int((h>>19)%17);
            const double angle=((h>>8)&255)*.02454;
            const float radius=2.f+float((h>>26)%4);
            for(int t=0;t<height;++t){
                const double drift=t*(.17+.04*((h>>4)&7));
                const double width=.48+radius*(1.-double(t)/height);
                double u=dx-drift*std::cos(angle),v=dz-drift*std::sin(angle);
                if(std::abs(u)+.75*std::abs(v)<width)
                    write(ground+1+t,t>height*.65?CrystalIce:BlueIce);
            }
        }
    }
    return highest;
}
const mcc::IR& router(TerrainPreset p){
    const std::string dir="assets/worldgen/26.3/";
    if(p==TerrainPreset::Amplified){static const auto ir=mcc::load_ir(dir+"amplified.json");return ir;}
    if(p==TerrainPreset::LargeBiomes){static const auto ir=mcc::load_ir(dir+"large_biomes.json");return ir;}
    static const auto ir=mcc::load_ir(dir+"overworld.json");return ir;
}
const mcc::TerrainModel& surface(bool regional){
    if(regional){
        static const auto model=mcc::load_terrain_model("assets/worldgen/26.3/surface.json","assets/worldgen/26.3/regions.json");
        return model;
    }
    static const auto rules=mcc::load_terrain_model("assets/worldgen/26.3/surface.json");
    return rules;
}
int solidHeight(const mcc::TerrainSeed& seed,mcc::VolumeEvaluator& eval,int x,int z){
    std::array<float,384> density{};
    eval.sample(seed.ir.root("final_density"),mcc::Volume{1,384,1,x,-64,z},density.data());
    for(int y=319;y> -64;--y)if(density[y+64]>0)return y;
    return -64;
}
}

struct Overworld263::State {
    std::unique_ptr<mcc::TerrainSeed> generator;
    std::vector<Block> palette;
    std::vector<Region> regions;
    std::vector<Habitat> habitats;
    std::vector<std::string> names;
    std::mutex mutex;
    using Result=std::shared_ptr<const TerrainChunk263>;
    using Key=std::pair<int,int>;
    std::list<Key> ready;
    struct Entry {std::shared_future<Result> result;std::list<Key>::iterator lru;};
    std::map<Key,Entry> chunks;
    using BiomeGrid=std::vector<uint8_t>;
    using Biomes=std::shared_future<BiomeGrid>;
    struct BiomeSlot {Key key;Biomes data;};
    std::array<BiomeSlot,32*32> biomeCache{};
    std::map<Key,std::shared_future<std::shared_ptr<const RiverBasin>>> basins;
    std::list<Key> nativeBasins;
    std::map<Key,std::shared_future<std::shared_ptr<const StreamPlate>>> plates;
    std::shared_ptr<const StreamPlate> plate(Key key){
        std::promise<std::shared_ptr<const StreamPlate>> writer;
        std::shared_future<std::shared_ptr<const StreamPlate>> result;
        {
            std::unique_lock lock(mutex);
            if(auto it=plates.find(key);it!=plates.end()){result=it->second;lock.unlock();return result.get();}
            result=writer.get_future().share();
            plates.emplace(key,result);
        }
        try{
            mcc::VolumeEvaluator eval(generator->ir,generator->tables);
            writer.set_value(std::make_shared<StreamPlate>(key.first,key.second,worldSeed,[&](int x,int z){
                return solidHeight(*generator,eval,x,z);
            }));
        }catch(...){writer.set_exception(std::current_exception());}
        std::lock_guard lock(mutex);
        if(plates.size()>80){
            for(auto it=plates.begin();it!=plates.end();++it)if(it->first!=key&&it->second.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                plates.erase(it);break;
            }
        }
        return result.get();
    }
    std::vector<Key> requested;
    std::condition_variable wake;
    std::thread prefetch;
    bool stopping=false;

    ~State(){
        {std::lock_guard lock(mutex);stopping=true;}
        wake.notify_one();
        if(prefetch.joinable())prefetch.join();
    }
    Result get(Key key);
    void warm(){
        for(;;){
            Key next;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return stopping||!requested.empty();});
                if(stopping)return;
                next=requested.back();requested.pop_back();
            }
            // Exceptions stay in the shared future for the requesting game thread.
            try{get(next);}catch(const std::exception&){}
        }
    }
    const int64_t worldSeed;
    const bool islands;
    const int landscape;
    const bool regional;
    std::unique_ptr<mcc::IR> regionalIR;
    uint32_t decorationSeed;
    std::unique_ptr<StreamPlanner> streams;
    const std::shared_ptr<char> surveyLifetime=std::make_shared<char>();

    explicit State(const Recipe& recipe):worldSeed(recipe.seed),islands(recipe.terrain==TerrainPreset::FloatingIslands),
        landscape(recipe.terrain==TerrainPreset::Superflat||islands?0:recipe.landscape),regional(recipe.landscape>=2),decorationSeed(uint32_t(recipe.seed)){
        if(islands||recipe.terrain==TerrainPreset::Superflat)return;
        const auto& rules=surface(regional);
        const auto& ir=router(recipe.terrain);
        if(regional){
            regionalIR=std::make_unique<mcc::IR>(ir);
            auto& n=regionalIR->noises;
            n["regions_unexplored:shield"]={1.,-5,3,"legacy",{1.,1.,1.}};
            n["regions_unexplored:surface_medium"]={1.,-6,4,"legacy",{1.,2.,1.5,1.}};
            n["regions_unexplored:weighted"]={1.,0,1,"legacy",{1.}};
        }
        generator=std::make_unique<mcc::TerrainSeed>(regional?*regionalIR:ir,rules,recipe.seed);
        for(const auto& b:rules.palette)palette.push_back(material(b));
        for(const auto& b:rules.biome_names){
            regions.push_back(region(b));habitats.push_back(HabitatFor(b));
            auto label=b.substr(b.find(':')+1);
            std::replace(label.begin(),label.end(),'_',' ');
            label.front()=char(std::toupper(label.front()));
            names.push_back(std::move(label));
        }
        for(size_t base=0;base<rules.placements.size();++base)for(auto& p:rules.placements[base]){
            if(habitats[p.biome]==Habitat::Barren)habitats[p.biome]=habitats[base];
            if(regions[p.biome]==Region::Meadow)regions[p.biome]=regions[base];
        }
        if(landscape>=3){
            streams=std::make_unique<StreamPlanner>(worldSeed,reinterpret_cast<intptr_t>(this),[](int64_t context,int x,int z){
                return reinterpret_cast<State*>(static_cast<intptr_t>(context))->streamSurvey(x,z);
            },landscape>=4);
        }
    }
    int streamSurvey(int x,int z) const{
        thread_local std::weak_ptr<char> owner;
        thread_local std::unique_ptr<mcc::VolumeEvaluator> evaluator;
        if(owner.lock()!=surveyLifetime){
            evaluator=std::make_unique<mcc::VolumeEvaluator>(generator->ir,generator->tables);
            owner=surveyLifetime;
        }
        auto& eval=*evaluator;
        constexpr const char* fields[]{"temperature","vegetation","continents","erosion","depth","ridges"};
        int64_t target[7]{};
        for(int k=0;k<6;++k)
            target[k]=mcc::quantize_coord(eval.point(generator->ir.root(std::string("climate/")+fields[k]),x,60,z));
        const int biome=generator->tree.leaf_biome(generator->tree.search(target,-1));
        const int wet=habitats[biome]==Habitat::Ocean?2:habitats[biome]==Habitat::River?1:0;
        // Format 9 used the preliminary aquifer surface for its drainage survey.
        const int level=landscape==4?int(std::lround(eval.point(generator->ir.root("aquifer/surface_level"),x,0,z)))
                                    :solidHeight(*generator,eval,x,z);
        return (wet<<16)|uint16_t(level);
    }
    std::shared_ptr<const RiverBasin> basin(Key key,bool native=true){
        std::shared_future<std::shared_ptr<const RiverBasin>> future;
        std::promise<std::shared_ptr<const RiverBasin>> promise;
        bool owner=false;
        {
            std::lock_guard lock(mutex);
            if(native){nativeBasins.remove(key);nativeBasins.push_back(key);if(nativeBasins.size()>16)nativeBasins.pop_front();}
            auto it=basins.find(key);
            if(it!=basins.end())future=it->second;
            else{future=promise.get_future().share();basins.emplace(key,future);owner=true;}
        }
        if(owner){
            try{
                mcc::VolumeEvaluator eval(generator->ir,generator->tables);
                auto height=[&](int x,int z){
                    const int h=solidHeight(*generator,eval,x,z);
                    return landscape==1?h+LandscapeLift(x,z,h,worldSeed):h;
                };
                auto outlet=[&](int x,int z,int){
                    constexpr const char* fields[]{"temperature","vegetation","continents","erosion","depth","ridges"};
                    int64_t target[7]{};
                    const int qx=int(std::floor(double(x)/4))*4,qz=int(std::floor(double(z)/4))*4;
                    for(int k=0;k<6;++k)target[k]=mcc::quantize_coord(eval.point(generator->ir.root(std::string("climate/")+fields[k]),qx,60,qz));
                    const int biome=generator->tree.leaf_biome(generator->tree.search(target,-1));
                    return habitats[biome]==Habitat::Ocean;
                };
                promise.set_value(std::make_shared<RiverBasin>(key.first*RiverBasin::Span,key.second*RiverBasin::Span,worldSeed,height,outlet));
            }catch(...){promise.set_exception(std::current_exception());}
            std::lock_guard lock(mutex);
            for(auto it=basins.begin();it!=basins.end()&&basins.size()>128;){
                if(it->first!=key&&std::find(nativeBasins.begin(),nativeBasins.end(),it->first)==nativeBasins.end()&&it->second.wait_for(std::chrono::seconds(0))==std::future_status::ready)it=basins.erase(it);
                else ++it;
            }
        }
        return future.get();
    }
    Biomes biomesAt(int cx,int cz,mcc::VolumeEvaluator& eval){
        std::unique_lock lock(mutex);
        auto& slot=biomeCache[(cz&31)*32+(cx&31)];
        if(slot.key==Key{cx,cz}&&slot.data.valid())return slot.data;
        std::promise<BiomeGrid> writer;
        auto result=writer.get_future().share();
        slot={{cx,cz},result};
        lock.unlock();
        try{
            BiomeGrid grid(16*(generator->ir.height/4));
            mcc::cpu_chunk_biomes(*generator,eval,cx,cz,grid.data());
            writer.set_value(std::move(grid));
        }catch(...){writer.set_exception(std::current_exception());}
        return result;
    }
    Result generate(int cx,int cz){
        auto chunk=std::make_shared<TerrainChunk263>();
        chunk->cx=cx;chunk->cz=cz;
        mcc::ChunkTerrain raw;
        if(generator){
            mcc::VolumeEvaluator eval(generator->ir,generator->tables);
            std::array<Biomes,9> neighbors;
            std::array<const uint8_t*,9> grids;
            for(int z=0;z<3;++z)for(int x=0;x<3;++x){
                auto& neighbor=neighbors[z*3+x];
                neighbor=biomesAt(cx+x-1,cz+z-1,eval);
                grids[z*3+x]=neighbor.get().data();
            }
            mcc::cpu_terrain_from_biomes(*generator,eval,cx,cz,grids.data(),raw);
            chunk->biomeNames.reserve(raw.biomes.size());
            for(auto id:raw.biomes)chunk->biomeNames.push_back(names[id].c_str());
            chunk->blocks.resize(raw.terrain.size());
            std::transform(raw.terrain.begin(),raw.terrain.end(),chunk->blocks.begin(),[&](uint16_t id){return palette[id];});
        }
        if(islands)GenerateSkyIslands(*chunk,worldSeed,false,{},regional);
        if(landscape){
            if(landscape==1)for(int z=0;z<16;++z)for(int x=0;x<16;++x){
                int top=319;while(top> -64&&!IsSolid(chunk->At(x,top,z)))--top;
                const int rise=LandscapeLift(cx*16+x,cz*16+z,top,worldSeed);
                for(int y=top+1;y<=top+rise;++y)
                    chunk->blocks[(y+64)*256+z*16+x]=y==top+rise?Block::Grass:y>top+rise-3?Block::Soil:(y/7)%3==0?Shale:Block::Stone;
            }
            if(streams)RasterStreams(*chunk,*streams,landscape);
            else if(regional)plate({int(std::floor(cx*16./StreamPlate::Span)),int(std::floor(cz*16./StreamPlate::Span))})->Raster(*chunk);
            else{
            const int x0=int(std::floor(double(cx*16-65)/RiverBasin::Span)),x1=int(std::floor(double(cx*16+80)/RiverBasin::Span));
            const int z0=int(std::floor(double(cz*16-65)/RiverBasin::Span)),z1=int(std::floor(double(cz*16+80)/RiverBasin::Span));
            for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)basin({x,z})->Raster(*chunk);
            }
            for(int z=0;z<16;++z)for(int x=0;x<16;++x){
                int top=319;while(top> -64&&!IsSolid(chunk->At(x,top,z)))--top;
                chunk->mainland[z*16+x]=short(top);
            }
            mcc::VolumeEvaluator eval(generator->ir,generator->tables);
            GenerateSkyIslands(*chunk,worldSeed,true,[&](int x,int z){
                const int h=solidHeight(*generator,eval,x,z);
                return landscape==1?h+LandscapeLift(x,z,h,worldSeed):h;
            },regional);
        }
        std::array<bool,256> streamColumns{};
        for(const auto& stream:chunk->streams)streamColumns[stream.column]=true;
        for(int z=0;z<16;++z)for(int x=0;x<16;++x){
            int col=z*16+x,wx=cx*16+x,wz=cz*16+z;
            auto& c=chunk->columns[col];
            const Column floating=c;
            c.decoration=Hash(wx,wz,decorationSeed+7);
            if(!generator&&!islands){c.height=-61;c.region=Region::Meadow;chunk->rainTop[col]=c.height;continue;}
            int top=c.height;
            if(generator){
                if(landscape&&!chunk->floating)top=chunk->mainland[col];
                else{
                    top=319;
                    while(top>-64&&!IsSolid(chunk->At(x,top,z)))--top;
                }
                int climateY=std::max(top,62);
                auto surfaceBiome=raw.biomes[((climateY+64)/4*4+z/4)*4+x/4];
                if(chunk->At(x,top,z)==Block::Grass&&(names[surfaceBiome].find("Snowy")!=std::string::npos||
                   names[surfaceBiome]=="Ice spikes"||names[surfaceBiome]=="Grove"))
                    chunk->blocks[(top+64)*256+col]=Block::Snow;
                top=glacialColumn(*chunk,x,z,top,names[surfaceBiome],decorationSeed,landscape>=5&&streamColumns[col]);
                c.height=short(top);
                int biome=((top+64)/4*4+z/4)*4+x/4;
                auto id=raw.biomes[biome];
                c.region=regions[id];c.habitat=habitats[id];c.biomeName=names[id].c_str();
                if(landscape&&streamColumns[col]){
                    c.habitat=Habitat::River;c.biomeName="River valley";
                }
                if(landscape&&floating.height>0){
                    c.region=floating.region;c.habitat=floating.habitat;c.biomeName=floating.biomeName;
                }
            }
            chunk->rainTop[col]=c.height;
            int start=-65;
            for(int y=-64;y<=319;++y){
                auto b=chunk->At(x,y,z);
                if(b==Block::Air){
                    if(y<=top&&start==-65)start=y;
                    continue;
                }
                if(b==Block::Stone||b==Block::Deep)
                    chunk->blocks[(y+64)*256+col]=b=VeinMaterial(wx,y,wz,top-y,decorationSeed,b);
                if(MineralRadiance(b)&&(x==0||z==0||x==15||z==15||!BlocksLight(chunk->At(x,y+1,z))||
                    !BlocksLight(chunk->At(x,y-1,z))||!BlocksLight(chunk->At(x+1,y,z))||!BlocksLight(chunk->At(x-1,y,z))||
                    !BlocksLight(chunk->At(x,y,z+1))||!BlocksLight(chunk->At(x,y,z-1))))
                    chunk->glowOres.push_back({wx,y,wz});
                if(y<=top){
                    if(!IsSolid(b)&&start==-65)start=y;
                    if(IsSolid(b)&&start!=-65){chunk->cavities[col].push_back({short(start),short(y-1)});start=-65;}
                }
                if(HasIceReflection(b))chunk->reflectiveIce.push_back({wx,y,wz});
                if(b!=Block::Water&&b!=TerrainLava)continue;
                if(y>chunk->rainTop[col])chunk->rainTop[col]=short(y);
                if(b==TerrainLava&&y>chunk->lavaCeiling)chunk->lavaCeiling=short(y);
                if(b==Block::Water){
                    ++chunk->waterCount;
                    Cell p{wx,y,wz};
                    if(x==0)chunk->edgeWater[0].push_back(p);
                    if(x==15)chunk->edgeWater[1].push_back(p);
                    if(z==0)chunk->edgeWater[2].push_back(p);
                    if(z==15)chunk->edgeWater[3].push_back(p);
                    auto open=[&](Block other){return !IsSolid(other)&&other!=Block::Water&&other!=TerrainLava;};
                    if((y>-64 && open(chunk->At(x,y-1,z))) ||
                       (x>0 && open(chunk->At(x-1,y,z))) || (x<15 && open(chunk->At(x+1,y,z))) ||
                       (z>0 && open(chunk->At(x,y,z-1))) || (z<15 && open(chunk->At(x,y,z+1))))
                        chunk->openWater.push_back(p);
                }
                auto exposed=[&](Block other){return (!IsSolid(other)||IsSlab(other)||IsStair(other)||other==StoneFragments)&&other!=b;};
                const bool stepWall=b==Block::Water&&y<319&&chunk->At(x,y+1,z)==Block::Water&&
                    ((x>0&&chunk->At(x-1,y+1,z)!=Block::Water)||(x<15&&chunk->At(x+1,y+1,z)!=Block::Water)||
                     (z>0&&chunk->At(x,y+1,z-1)!=Block::Water)||(z<15&&chunk->At(x,y+1,z+1)!=Block::Water));
                if(x==0||x==15||z==0||z==15||stepWall||exposed(chunk->At(x,y+1,z))||exposed(chunk->At(x,y-1,z))||
                   exposed(chunk->At(x-1,y,z))||exposed(chunk->At(x+1,y,z))||
                   exposed(chunk->At(x,y,z-1))||exposed(chunk->At(x,y,z+1)))
                    (b==Block::Water?chunk->waterFaces:chunk->lavaFaces).push_back({wx,y,wz});
            }
        }
        std::sort(chunk->streams.begin(),chunk->streams.end(),[](const auto& a,const auto& b){return a.column<b.column;});
        return chunk;
    }
};
Overworld263::Overworld263(const Recipe& recipe):state_(std::make_shared<State>(recipe)){}

std::shared_ptr<const TerrainChunk263> Overworld263::ChunkAt(int x,int z){
    return state_->get({x,z});
}

Overworld263::State::Result Overworld263::State::get(Key key){
    std::shared_future<Result> future;
    std::promise<Result> promise;
    {
        std::lock_guard lock(mutex);
        auto it=chunks.find(key);
        if(it!=chunks.end()){
            if(it->second.lru!=ready.end())ready.splice(ready.end(),ready,it->second.lru);
            future=it->second.result;
        }else{
            future=promise.get_future().share();
            chunks.emplace(key,Entry{future,ready.end()});
            future={}; // This caller owns generation.
        }
    }
    if(future.valid())return future.get();
    Result value;
    try{value=generate(key.first,key.second);}
    catch(...){promise.set_exception(std::current_exception());}
    if(value)promise.set_value(value);
    {
        std::lock_guard lock(mutex);
        auto& entry=chunks.at(key);
        future=entry.result;
        entry.lru=ready.insert(ready.end(),key);
        while(ready.size()>384){chunks.erase(ready.front());ready.pop_front();}
    }
    return future.get();
}

std::array<SurveyColumn,81> Overworld263::Horizon(int x,int z,int step)const{
    std::array<SurveyColumn,81> result{};
    auto& s=*state_;
    if(!s.generator||step<=2){
        for(int j=0;j<9;++j)for(int i=0;i<9;++i){
            auto chunk=s.get({int(std::floor(double(x+i*step)/16)),int(std::floor(double(z+j*step)/16))});
            const int col=((z+j*step)&15)*16+((x+i*step)&15);
            const auto& c=chunk->columns[col];
            const int ground=s.landscape&&chunk->floating?chunk->mainland[col]:c.height;
            int surface=ground;
            const int ceiling=s.landscape&&chunk->floating?ground+4:319;
            while(surface<ceiling&&chunk->At(x+i*step,surface+1,z+j*step)==Block::Water)++surface;
            Block top=chunk->At(x+i*step,ground,z+j*step);
            result[j*9+i]={short(surface),short(ground),ground<surface?Block::Water:top,c.region,c.habitat};
        }
        return result;
    }
    auto& g=*s.generator;
    mcc::VolumeEvaluator eval(g.ir,g.tables);
    constexpr const char* climate[]{"temperature","vegetation","continents","erosion","depth","ridges"};
    for(int j=0;j<9;++j)for(int i=0;i<9;++i){
        const int wx=x+i*step,wz=z+j*step;
        int height=319;
        const int density=g.ir.root("final_density");
        while(height> -64 && eval.point(density,wx,height,wz)<=0)height-=4;
        for(int h=std::min(319,height+3);h>height;--h)
            if(eval.point(density,wx,h,wz)>0){height=h;break;}
        if(s.landscape==1)height+=LandscapeLift(wx,wz,height,s.worldSeed);
        int64_t target[7]{};
        for(int k=0;k<6;++k)target[k]=mcc::quantize_coord(eval.point(g.ir.root(std::string("climate/")+climate[k]),wx,height,wz));
        const int base=g.tree.leaf_biome(g.tree.search(target,-1));
        const int biome=g.tm.regionalBiome(base,target,s.regional?g.tm.regionRoll(wx,wz,s.worldSeed):0);
        const auto habitat=s.habitats[biome];
        Block top=Block::Grass;
        if(habitat==Habitat::Desert||habitat==Habitat::Beach)top=Block::Sand;
        else if(habitat==Habitat::Alpine||std::string_view(s.names[biome]).find("Snow")!=std::string_view::npos)top=Block::Snow;
        else if(habitat==Habitat::Rocky)top=Block::Stone;
        int water=62;
        if(s.landscape==2){
            auto plate=s.plate({int(std::floor(double(wx)/StreamPlate::Span)),int(std::floor(double(wz)/StreamPlate::Span))});
            if(auto river=plate->Sample(wx,wz,height)){height=river->ground;water=river->water;top=water>height?RiverClay:Block::Grass;}
        }else if(s.landscape==1){
            const int x0=int(std::floor(double(wx-65)/RiverBasin::Span)),x1=int(std::floor(double(wx+65)/RiverBasin::Span));
            const int z0=int(std::floor(double(wz-65)/RiverBasin::Span)),z1=int(std::floor(double(wz+65)/RiverBasin::Span));
            for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)if(auto river=s.basin({x,z},false)->Sample(wx,wz,height)){
                height=river->ground;water=river->water;top=water>height?RiverClay:Block::Grass;
            }
        }
        result[j*9+i]={short(std::max(height,water)),short(height),height<water?Block::Water:top,s.regions[biome],habitat};
    }
    if(s.streams){
        std::array<int,81*5> samples{};
        for(size_t i=0;i<result.size();++i)samples[i*5]=result[i].ground;
        s.streams->Columns(x,z,9,step,samples.data());
        for(size_t i=0;i<result.size();++i){
            auto* p=samples.data()+5*i;
            if(s.landscape>=4)FitStreamToSurface(p,result[i].ground,result[i].surface,s.landscape);
            if(p[0]==std::numeric_limits<int>::min())continue;
            result[i].ground=short(p[0]);result[i].surface=short(std::max(p[0],p[1]));
            result[i].block=p[0]<p[1]?Block::Water:Block::Grass;
        }
    }
    return result;
}
bool Overworld263::PrepareNeighborhood(int cx,int cz){
    auto& s=*state_;
    std::lock_guard lock(s.mutex);
    // Only the current frontier is urgent. Superseded camera positions never
    // accumulate in this queue; running generators can still fill the shared cache.
    s.requested.clear();
    bool complete=true;
    for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
        State::Key key{cx+x,cz+z};
        auto it=s.chunks.find(key);
        if(it==s.chunks.end()){
            s.requested.push_back(key);
            complete=false;
        }else if(it->second.lru==s.ready.end())complete=false;
        else s.ready.splice(s.ready.end(),s.ready,it->second.lru);
    }
    if(!s.requested.empty()){
        std::sort(s.requested.begin(),s.requested.end(),[&](auto a,auto b){
            const int ax=a.first-cx,az=a.second-cz,bx=b.first-cx,bz=b.second-cz;
            return ax*ax+az*az>bx*bx+bz*bz;
        });
        if(!s.prefetch.joinable())s.prefetch=std::thread([&s]{s.warm();});
        s.wake.notify_one();
    }
    return complete;
}
}
