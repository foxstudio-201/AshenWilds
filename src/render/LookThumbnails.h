#pragma once
#include "render/PlayerRig.h"
#include "render/Wardrobe.h"

// A separate fitting dummy keeps catalogue renders independent of the live animation.
class LookThumbnails {
public:
    void Prepare(const std::vector<Appearance>& looks,Part focus,const std::filesystem::path& images);
    Texture2D At(int slot) const;
    void Release();
private:
    struct Slot {Appearance look;Part focus=Part::Count;RenderTexture2D target{};};
    void Initialize(const std::filesystem::path& images);
    void Paint(Slot& slot,const Appearance& look,Part focus);
    Model dummy_{};
    Wardrobe clothes_;
    PlayerRig rig_;
    std::vector<Transform> pose_;
    std::vector<Slot> slots_;
    Shader shader_{};
};
