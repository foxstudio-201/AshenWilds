#pragma once
#include "world/VoxelWorld.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <span>

namespace wilds::horizon {

// Four adjacent child columns collapse to one. Walk their material boundaries
// so a cave, an overhang, and water above the cave stay separate.
inline LodColumn reduce(const std::array<const LodColumn*,4>& children){
    LodColumn out;
    out.habitat=children[0]->habitat;
    std::array<size_t,4> index{};
    for(int y=-64;y<320;){
        int next=320,occupied=0;
        std::array<Block,4> blocks{};
        for(size_t i=0;i<4;++i){
            const auto& spans=children[i]->spans;
            while(index[i]<spans.size()&&spans[index[i]].high<=y)++index[i];
            if(index[i]==spans.size())continue;
            const auto& s=spans[index[i]];
            if(s.low>y){next=std::min(next,int(s.low));continue;}
            next=std::min(next,int(s.high));blocks[occupied++]=s.material;
        }
        if(occupied>=2){
            int best=0;Block material=blocks[0];
            for(int i=0;i<occupied;++i){
                int count=int(std::count(blocks.begin(),blocks.begin()+occupied,blocks[i]));
                if(count>best){best=count;material=blocks[i];}
            }
            if(!out.spans.empty()&&out.spans.back().high==y&&out.spans.back().material==material)
                out.spans.back().high=short(next);
            else out.spans.push_back({short(y),short(next),material});
        }
        y=next;
    }
    return out;
}

// The versioned directory identifies the generator and format. The complete
// section (halo included) is published by rename after the last byte is written.
inline bool readSection(const std::filesystem::path& path,std::span<LodColumn> columns){
    std::ifstream file(path,std::ios::binary);
    if(!file)return false;
    auto word=[&](){uint16_t n=0;file.read(reinterpret_cast<char*>(&n),sizeof n);return int(n);};
    if(word()!=0x5741||word()!=int(columns.size()))return false;
    for(auto& column:columns){
        int habitat=word(),runs=word();
        if(!file||habitat>int(Habitat::Barren)||runs>384)return false;
        column.habitat=Habitat(habitat);
        column.spans.clear();column.spans.reserve(runs);
        int last=-64;
        for(int n=0;n<runs;++n){
            int lo=word()-64,hi=word()-64,kind=word();
            if(!file||lo<last||hi<=lo||hi>320||!KnownBlock(kind)||kind==int(Block::Air))return false;
            column.spans.push_back({short(lo),short(hi),Block(kind)});last=hi;
        }
    }
    return file.peek()==std::char_traits<char>::eof();
}
inline bool writeSection(const std::filesystem::path& path,std::span<const LodColumn> columns){
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return false;
    static std::atomic_uint sequence{};
    auto tmp=path;
    tmp+=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence++)+".tmp";
    std::ofstream file(tmp,std::ios::binary|std::ios::trunc);
    if(!file)return false;
    auto word=[&](uint16_t n){file.write(reinterpret_cast<const char*>(&n),sizeof n);};
    word(0x5741);word(uint16_t(columns.size()));
    for(const auto& column:columns){
        word(uint16_t(column.habitat));word(uint16_t(column.spans.size()));
        for(const auto& s:column.spans){word(s.low+64);word(s.high+64);word(uint16_t(s.material));}
    }
    file.close();
    if(file){std::filesystem::rename(tmp,path,ec);if(!ec)return true;}
    std::filesystem::remove(tmp,ec);
    return false;
}
} // namespace wilds::horizon
