#pragma once
#include "raylib.h"
#include <array>
#include <cstdint>
#include <map>

namespace wilds {
class VoxelWorld;
class DragonRenderer;
struct PlasmaBolt;
class PlasmaEffects {
public:
    void Load();
    void Release();
    void Reset(){mouths_.clear();}
    std::array<Vector4,2> Lights(const VoxelWorld& world,DragonRenderer& dragons,Vector3 eye);
    void Draw(const VoxelWorld& world,const DragonRenderer& dragons,const Camera3D& camera,float time) const;
private:
    struct Mouth {Vector3 position{};bool active=false;};
    std::map<uint32_t,Mouth> mouths_;
    Texture2D glow_{},ribbon_{},smoke_{};
    Vector3 Path(const PlasmaBolt& bolt,float distance) const;
    void Trail(const PlasmaBolt& bolt,const Camera3D& camera,float age,float time) const;
};
}
