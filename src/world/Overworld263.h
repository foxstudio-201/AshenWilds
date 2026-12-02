#pragma once
#include "world/VoxelWorld.h"

namespace wilds {
struct TerrainChunk263 {
    int cx,cz;
    std::vector<Block> blocks;
    std::vector<const char*> biomeNames;
    std::array<Column,256> columns{};
    std::array<short,256> rainTop{};
    std::array<VoxelWorld::CaveColumn,256> cavities;
    std::vector<Cell> waterFaces,lavaFaces,reflectiveIce,glowOres;
    int waterCount=0;
    short lavaCeiling=-65;
    Block At(int x,int y,int z) const {
        if(y< -64||y>319)return Block::Air;
        if(blocks.empty())return y==-64?Block::Bedrock:y<=-62?Block::Soil:y==-61?Block::Grass:Block::Air;
        return blocks[(y+64)*256+(z&15)*16+(x&15)];
    }
};

class Overworld263 {
public:
    explicit Overworld263(const Recipe& recipe);
    std::shared_ptr<const TerrainChunk263> ChunkAt(int cx,int cz);
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
