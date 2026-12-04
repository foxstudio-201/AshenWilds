#pragma once
#include "raylib.h"
#include <array>

namespace wilds {
class DragonSpear {
public:
    void Load();
    void Release();
    void Draw(Shader shader,Matrix pose,float time) const;
    void DrawGlow(Matrix pose,float time) const;
    void DrawIcon(Rectangle box) const;
    std::array<const Mesh*,5> RestMeshes() const {
        return {&shaft_,&core_,&rings_[0].mesh,&rings_[1].mesh,&rings_[2].mesh};
    }
private:
    Mesh shaft_{},core_{};
    struct Ring {Mesh mesh{};int turns=0;};
    std::array<Ring,3> rings_{};
    Vector3 center_{};
    float period_=4;
    Texture2D icon_{};
    Material material_{};
    Shader glow_{};
};
}
