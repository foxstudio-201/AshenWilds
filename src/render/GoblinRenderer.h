#pragma once
#include "render/BlockLibrary.h"
#include "render/GoblinRagdoll.h"
#include "world/VoxelWorld.h"
#include <array>

namespace wilds {
BlockModel LoadItemMesh(const std::filesystem::path& path,int atlasTile);
void PaintMobItems(Image& atlas);
Mesh LoadCreatureMesh(const std::filesystem::path& path);
class GoblinRenderer {
public:
    void Load();
    void Release();
    std::optional<MobView> Eyes(const Goblin& g) const;
    void Draw(const Goblin& g,Material terrain,const Mesh* held) const;
    void DrawOrb(const ExperienceOrb& orb,Material terrain) const;
    void GatherCorpseContacts(GoblinRagdoll::Contacts& contacts) const{
        for(auto& [id,body]:corpses_)body.AddContacts(contacts);
    }
    void UpdateCorpses(const VoxelWorld& world,const GoblinRagdoll::Contacts* contacts);
    void ClearCorpses(){corpses_.clear();}
    void DrawCorpse(uint32_t id,Material terrain) const;
    Vector3 CorpseCenter(uint32_t id) const;
private:
    struct Joint {Vector3 offset;Quaternion rotation;};
    struct Sample {std::vector<Joint> pose;Vector4 eyes;};
    struct Motion {float duration;std::vector<Sample> samples;};
    struct Part {unsigned joint,material;Mesh mesh;Vector3 center{};};
    std::vector<Part> parts_;
    std::vector<GoblinBone> bones_;
    std::vector<int> face_;
    size_t head_=0,neck_=0,pelvis_=0;
    Vector3 faceForward_{};
    std::map<uint32_t,GoblinRagdoll> corpses_;
    mutable GoblinPose scratchPose_;
    void Evaluate(const Goblin& goblin,Vector4& eyes,GoblinPose& pose) const;
    void DrawPose(const GoblinPose& pose,Vector4 eyes,Material terrain) const;
    std::array<Motion,15> clips_;
    Material skin_{};
    Mesh orb_{};
    Texture2D body_{},orbColor_{};
    std::array<Texture2D,27> eyes_{};
};
}
