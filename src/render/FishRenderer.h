#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"

namespace wilds {
class ItemContact;
class FishRenderer {
public:
    void Load();
    void Release();
    bool Touches(const Fish& mob,const ItemContact& item) const;
    void Draw(const Fish& fish,Material terrain) const;
    void DrawRoe(const FishRoe& roe,Material terrain) const;
private:
    std::array<Matrix,32> Pose(const Fish& fish) const;
    static constexpr int Frames=24;
    struct Bone {
        int parent,spine;
        Vector3 pivot,hinge;
        Mesh mesh{};
        std::array<std::array<Vector3,Frames>,3> motion;
    };
    struct Species {
        std::vector<Bone> bones;
        std::vector<Texture2D> colors;
    };
    std::array<Species,FishKinds.size()> species_;
    Material skin_{};
    Mesh egg_{};
};
}
