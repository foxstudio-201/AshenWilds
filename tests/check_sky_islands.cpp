#include "world/Overworld263.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

namespace wilds {
void CheckSkyIslands(const std::filesystem::path& dir){
    auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    Recipe recipe{"Sky islands",Mode::Creative,-4172144997902289642LL,1,1,TerrainPreset::FloatingIslands};
    Overworld263 terrain(recipe);
    std::set<int> streams,landings;
    std::set<std::string_view> biomes;
    int dry=0,empty=0,stacked=0,falls=0;
    // Side silhouette of the main island, excluding the lower landing islands.
    std::array<int,81> underside;
    underside.fill(319);
    Cell spring{};
    for(int cz=2;cz<=8;++cz)for(int cx=1;cx<=12;++cx){
        auto chunk=terrain.ChunkAt(cx,cz);
        for(auto p:chunk->springs)if(p.y>spring.y)spring=p;
        for(int i=0;i<256;++i){
            const auto& column=chunk->columns[i];
            if(column.height<0){++empty;continue;}
            const int x=cx*16+i%16,z=cz*16+i/16;
            if(x>=37&&x<=117&&z>=68&&z<=112&&column.height>=169){
                int y=column.height;
                while(y>-64&&IsSolid(chunk->At(i%16,y-1,i/16)))--y;
                underside[x-37]=std::min(underside[x-37],y);
            }
            biomes.insert(column.biomeName);
            if(chunk->At(i%16,column.height+1,i/16)==Block::Air)++dry;
            if(chunk->cavities[i].size()>1)++stacked;
            check(chunk->At(i%16,-64,i/16)!=Block::Bedrock,"islands have open sky below");
        }
        for(auto span:chunk->streams){
            if(span.velocity[1]>=0){streams.insert(span.high);continue;}
            if(span.high-span.low<8)continue;
            ++falls;
            int x=span.column%16,z=span.column/16;
            check(chunk->At(x,span.low,z)==Block::Water&&chunk->At(x,span.high,z)==Block::Water,"connected waterfall");
            if(span.low>0)landings.insert(span.low);
        }
    }
    check(dry&&empty&&stacked&&biomes.size()>=3,"separate, layered islands and biomes");
    check(streams.size()>6&&landings.size()>=2&&falls&&spring.y>0,"rivers and cascades at multiple elevations");
    check(*std::max_element(underside.begin(),underside.end())<319,"continuous main island silhouette across chunks");
    const int tip=*std::min_element(underside.begin(),underside.end());
    // Separate teeth have sky between them at the same elevation. A deep
    // but rounded underside still has just one continuous run at every cut.
    int separated=0;
    for(int cut=tip+3;cut<=tip+12;++cut){
        int runs=0;
        for(size_t k=0;k<underside.size();++k)
            if(underside[k]<=cut&&(k==0||underside[k-1]>cut))++runs;
        separated=std::max(separated,runs);
    }
    check(separated>=3&&tip<=140,"multiple deep stone spurs separated by sky");
    auto other=recipe;other.seed+=int64_t(1)<<32;
    Overworld263 repeat(recipe),different(other);
    check(terrain.ChunkAt(-8,-9)->blocks==repeat.ChunkAt(-8,-9)->blocks,"signed coordinates repeat");
    check(terrain.ChunkAt(5,5)->blocks!=different.ChunkAt(5,5)->blocks,"full 64-bit terrain seed");
    VoxelWorld world(recipe);world.GenerateRows(Side);
    auto s=world.spawn;
    check(IsSolid(world.Get(s.x,s.y-1,s.z))&&!world.Water(s.x,s.y,s.z),"dry, supported spawn");
    check(world.Water(spring.x,spring.y,spring.z)==Full,"full spring");
    world.player.belt[0]={WoodBucket,1};
    check(world.UseWoodBucket(spring,spring)&&!world.Water(spring.x,spring.y,spring.z),"scoop spring");
    world.Flow();
    check(world.Water(spring.x,spring.y,spring.z)==Full,"spring supplies new water");
    check(world.Set(spring,Block::Stone),"cap spring");
    world.Flow();check(!world.Water(spring.x,spring.y,spring.z),"capped spring stays dry");
    check(world.Set(spring,Block::Air),"uncover spring");world.Flow();
    check(world.Water(spring.x,spring.y,spring.z)>0,"uncovered spring flows again");
    world.player.x=160;world.player.z=131;world.player.y=151;world.player.yaw=-.83f;world.player.pitch=.07f;world.player.flying=true;
    std::filesystem::create_directories(dir);
    auto file=dir/"sky-islands.realm";
    check(world.Save(file),"save sky islands");
    VoxelWorld copy({});check(copy.Restore(file)&&copy.recipe.terrain==recipe.terrain&&copy.recipe.seed==recipe.seed,"restore islands");
    check(copy.Water(spring.x,spring.y,spring.z)==world.Water(spring.x,spring.y,spring.z),"restore spring volume");
    std::cout<<"PASS sky islands: "<<biomes.size()<<" biomes, "<<streams.size()<<" river heights, "<<falls
             <<" waterfall columns, "<<landings.size()<<" impact heights, spring "<<spring.x<<","<<spring.y<<","<<spring.z<<std::endl;
}
}
