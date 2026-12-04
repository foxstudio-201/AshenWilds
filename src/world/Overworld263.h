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
    struct StreamSpan {int column,low,high;std::array<float,3> velocity;};
    std::vector<StreamSpan> streams;
    std::vector<Cell> waterFaces,lavaFaces,reflectiveIce,glowOres,springs;
    int waterCount=0;
    short lavaCeiling=-65;
    Block At(int x,int y,int z) const {
        if(y< -64||y>319)return Block::Air;
        if(blocks.empty())return y==-64?Block::Bedrock:y<=-62?Block::Soil:y==-61?Block::Grass:Block::Air;
        return blocks[(y+64)*256+(z&15)*16+(x&15)];
    }
};

void GenerateSkyIslands(TerrainChunk263& chunk,int64_t seed);

class Overworld263 {
public:
    explicit Overworld263(const Recipe& recipe);
    std::shared_ptr<const TerrainChunk263> ChunkAt(int cx,int cz);
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
