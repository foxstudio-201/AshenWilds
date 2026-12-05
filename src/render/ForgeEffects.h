#pragma once
#include "raylib.h"
#include <cstdint>
#include <vector>

namespace wilds {
class ForgeEffects {
public:
    void Load();
    void Release();
    void HammerSparks(const Camera3D& camera,Vector3 contact,float age,uint32_t seed,bool perfect) const;
    struct Puff{Vector3 at;float size,roll,depth;Color tint;};
    void AppendSmoke(std::vector<Puff>& puffs,const Camera3D& camera,Vector3 chimney,Vector3 wind,float daylight,float clock,uint32_t seed) const;
    void DrawSmoke(std::vector<Puff>& puffs,const Camera3D& camera,bool layer) const;
    void KilnEmbers(const Camera3D& camera,Vector3 chimney,Vector3 mouth,Vector3 wind,float clock,uint32_t seed) const;
private:
    void HotStreak(const Camera3D& camera,Vector3 tail,Vector3 mid,Vector3 head,float width,float heat,float fade) const;
    Texture2D glow_{},ribbon_{},smoke_{};
    Shader smokeLayerShader_{};
};
}
