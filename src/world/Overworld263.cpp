#include "world/Overworld263.h"
#include "world/Ecology.h"
#include <cctype>
#include "mccuda/terrain.h"
#include <algorithm>
#include <cmath>
#include <future>
#include <mutex>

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
int glacialColumn(TerrainChunk263& chunk,int x,int z,int ground,std::string_view biome,uint32_t seed){
    const bool sea=biome.find("frozen ocean")!=biome.npos||biome.find("Frozen ocean")!=biome.npos;
    const bool spires=biome=="Ice spikes"||biome=="Frozen peaks";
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
const mcc::TerrainModel& surface(){
    static const auto rules=mcc::load_terrain_model("assets/worldgen/26.3/surface.json");
    return rules;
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
    struct Entry {std::shared_future<Result> result;uint64_t used;};
    std::map<std::pair<int,int>,Entry> chunks;
    uint64_t clock=0;
    const int64_t worldSeed;
    const bool islands;
    uint32_t decorationSeed;

    explicit State(const Recipe& recipe):worldSeed(recipe.seed),islands(recipe.terrain==TerrainPreset::FloatingIslands),decorationSeed(uint32_t(recipe.seed)){
        if(islands||recipe.terrain==TerrainPreset::Superflat)return;
        const auto& rules=surface();
        generator=std::make_unique<mcc::TerrainSeed>(router(recipe.terrain),rules,recipe.seed);
        for(const auto& b:rules.palette)palette.push_back(material(b));
        for(const auto& b:rules.biome_names){
            regions.push_back(region(b));habitats.push_back(HabitatFor(b));
            auto label=b.substr(b.find(':')+1);
            std::replace(label.begin(),label.end(),'_',' ');
            label.front()=char(std::toupper(label.front()));
            names.push_back(std::move(label));
        }
    }
    Result generate(int cx,int cz){
        auto chunk=std::make_shared<TerrainChunk263>();
        chunk->cx=cx;chunk->cz=cz;
        mcc::ChunkTerrain raw;
        if(generator){
            mcc::cpu_generate_terrain(*generator,cx,cz,raw);
            chunk->biomeNames.reserve(raw.biomes.size());
            for(auto id:raw.biomes)chunk->biomeNames.push_back(names[id].c_str());
            chunk->blocks.resize(raw.terrain.size());
            std::transform(raw.terrain.begin(),raw.terrain.end(),chunk->blocks.begin(),[&](uint16_t id){return palette[id];});
        }
        if(islands)GenerateSkyIslands(*chunk,worldSeed);
        for(int z=0;z<16;++z)for(int x=0;x<16;++x){
            int col=z*16+x,wx=cx*16+x,wz=cz*16+z;
            auto& c=chunk->columns[col];
            c.decoration=Hash(wx,wz,decorationSeed+7);
            if(!generator&&!islands){c.height=-61;c.region=Region::Meadow;chunk->rainTop[col]=c.height;continue;}
            int top=c.height;
            if(generator){
                top=319;
                while(top>-64&&!IsSolid(chunk->At(x,top,z)))--top;
                int climateY=std::max(top,62);
                auto surfaceBiome=raw.biomes[((climateY+64)/4*4+z/4)*4+x/4];
                if(chunk->At(x,top,z)==Block::Grass&&(names[surfaceBiome].find("Snowy")!=std::string::npos||
                   names[surfaceBiome]=="Ice spikes"||names[surfaceBiome]=="Grove"))
                    chunk->blocks[(top+64)*256+col]=Block::Snow;
                top=glacialColumn(*chunk,x,z,top,names[surfaceBiome],decorationSeed);
                c.height=short(top);
                int biome=((top+64)/4*4+z/4)*4+x/4;
                auto id=raw.biomes[biome];
                c.region=regions[id];c.habitat=habitats[id];c.biomeName=names[id].c_str();
            }
            chunk->rainTop[col]=c.height;
            int start=-65;
            for(int y=-64;y<=319;++y){
                auto b=chunk->At(x,y,z);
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
                if(b==Block::Water)++chunk->waterCount;
                auto exposed=[&](Block other){return !IsSolid(other)&&other!=b;};
                if(x==0||x==15||z==0||z==15||exposed(chunk->At(x,y+1,z))||
                   exposed(chunk->At(x-1,y,z))||exposed(chunk->At(x+1,y,z))||
                   exposed(chunk->At(x,y,z-1))||exposed(chunk->At(x,y,z+1)))
                    (b==Block::Water?chunk->waterFaces:chunk->lavaFaces).push_back({wx,y,wz});
            }
        }
        return chunk;
    }
};
Overworld263::Overworld263(const Recipe& recipe):state_(std::make_shared<State>(recipe)){}

std::shared_ptr<const TerrainChunk263> Overworld263::ChunkAt(int x,int z){
    std::shared_future<State::Result> future;
    std::promise<State::Result> promise;
    bool producer=false;
    {
        std::lock_guard lock(state_->mutex);
        auto& cache=state_->chunks;
        auto it=cache.find({x,z});
        if(it==cache.end()){
            if(cache.size()>=384){
                auto oldest=cache.end();
                for(auto i=cache.begin();i!=cache.end();++i)
                    if((oldest==cache.end()||i->second.used<oldest->second.used)&&i->second.result.wait_for(std::chrono::seconds(0))==std::future_status::ready)oldest=i;
                if(oldest!=cache.end())cache.erase(oldest);
            }
            future=promise.get_future().share();cache.emplace(std::pair{x,z},State::Entry{future,++state_->clock});producer=true;
        }else{it->second.used=++state_->clock;future=it->second.result;}
    }
    if(producer){try{promise.set_value(state_->generate(x,z));}catch(...){promise.set_exception(std::current_exception());}}
    return future.get();
}
}
