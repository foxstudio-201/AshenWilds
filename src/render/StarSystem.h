#pragma once
#include "raylib.h"
#include <array>
#include <cstdint>

namespace wilds {
class StarSystem {
public:
    void Draw(float time, uint32_t seed, bool returning, int width, int height, Texture2D glow);
    void Release();
private:
    void Load();
    void Body(int index, Vector3 position, float scale, float spin, float tilt);
    std::array<Model,11> bodies_{};
    Shader sky_{}, surface_{};
};
}
