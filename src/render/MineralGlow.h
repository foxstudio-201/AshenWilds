#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include <map>

namespace wilds {
constexpr float OreGlowRadius=2.f,DropGlowRadius=.85f;
struct MineralGlowSource {
    float x,y,z;
    uint16_t color;
    bool operator==(const MineralGlowSource&) const=default;
};
class MineralGlowField {
public:
    void Stamp(const VoxelWorld& world,MineralGlowSource source,float radius);
private:
    friend struct MineralGlowTexture;
    std::map<std::array<int,3>,std::vector<Vector4>> bins_;
};
struct MineralGlowTexture {
    Texture2D texture{};
    std::array<int,3> extent{};
    void Upload(const MineralGlowField& field);
    void Bind(Shader shader,bool dropped) const;
    void Clear();
};
}
