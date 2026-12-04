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
    struct Dummy {Model model{};Wardrobe clothes;PlayerRig rig;std::vector<Transform> pose;};
    void Initialize(Dummy& dummy,bool female,const std::filesystem::path& images);
    void Paint(Slot& slot,Dummy& dummy,const Appearance& look,Part focus);
    std::array<Dummy,2> bodies_;
    std::vector<Slot> slots_;
    Shader shader_{};
};
