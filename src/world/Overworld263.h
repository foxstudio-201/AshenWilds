#pragma once
#include "world/VoxelWorld.h"
#include <functional>

namespace wilds {
struct TerrainChunk263 {
    int cx,cz;
    std::vector<Block> blocks;
    std::vector<const char*> biomeNames;
    std::array<Column,256> columns{};
    std::array<short,256> rainTop{};
    std::array<short,256> mainland{};
    std::array<VoxelWorld::CaveColumn,256> cavities;
    struct StreamSpan {int column,low,high;std::array<float,3> velocity;};
    std::vector<StreamSpan> streams;
    std::vector<Cell> waterFaces,lavaFaces,reflectiveIce,glowOres,springs;
    std::vector<Cell> openWater;
    std::array<std::vector<Cell>,4> edgeWater; // west, east, north, south
    int waterCount=0;
    bool floating=false;
    short lavaCeiling=-65;
    Block At(int x,int y,int z) const {
        if(y< -64||y>319)return Block::Air;
        if(blocks.empty())return y==-64?Block::Bedrock:y<=-62?Block::Soil:y==-61?Block::Grass:Block::Air;
        return blocks[(y+64)*256+(z&15)*16+(x&15)];
    }
};

void GenerateSkyIslands(TerrainChunk263& chunk,int64_t seed,bool overlay=false,const std::function<int(int,int)>& ground={},bool varied=false);

class Overworld263 {
public:
    explicit Overworld263(const Recipe& recipe);
    bool PrepareNeighborhood(int cx,int cz);
    std::shared_ptr<const TerrainChunk263> ChunkAt(int cx,int cz);
    std::array<SurveyColumn,81> Horizon(int x,int z,int step) const;
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
