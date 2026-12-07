#pragma once
#include "render/BlockLibrary.h"
#include "render/GoblinRagdoll.h"
#include "world/VoxelWorld.h"
#include <array>

namespace wilds {
class ItemContact;
BlockModel LoadItemMesh(const std::filesystem::path& path,int atlasTile);
void PaintMobItems(Image& atlas);
// Tile 127 keeps its last cell for riding equipment. The unused bottom rows
// of tile 126 follow the two-column grid of ordinary creature eggs.
constexpr int DragonEggTile(int index){return index<31?127:126;}
constexpr int ExtraEggTop=(int(std::size(SpawnEggs))+1)/2*32;
constexpr int DragonEggLeft(int index){return (index<31?index:index-31)%4*32;}
constexpr int DragonEggTop(int index){return index<31?index/4*16:ExtraEggTop+(index-31)/4*16;}
static_assert(DragonEggTop(DragonCount+HatchCount-1)+16<=128);
Mesh LoadCreatureMesh(const std::filesystem::path& path);
Mesh LoadCreatureMesh(std::istream& in);
class GoblinRenderer {
public:
    void Load();
    void Release();
    std::optional<MobView> Eyes(const Goblin& g) const;
    bool Touches(const Goblin& mob,const ItemContact& item) const;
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
