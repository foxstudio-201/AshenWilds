#pragma once

#include "raylib.h"

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

// Static, Y-up block assets. The title and future world builders place the same models.
enum BlockFace : unsigned {
    West=1, East=2, North=4, South=8, Top=16, Bottom=32, AllFaces=63
};
struct BlockVertex { Vector3 position, normal; Vector2 uv; };
struct BlockTriangle { std::array<BlockVertex,3> vertices; unsigned face; int material; };
using BlockModel = std::vector<BlockTriangle>;

struct DesertModels {BlockModel blossom,fruit,stick,tumbleweed,slab;
    std::array<BlockModel,3> stairs{};};

struct BlockMaterial {
    std::filesystem::path albedo;
    Vector3 emission;
    bool foliage;
    float roughness;
};

class BlockLibrary {
public:
    explicit BlockLibrary(const std::filesystem::path& directory,const char* catalog="catalog.txt");
    const BlockModel& Get(const std::string& id) const;
    const std::vector<BlockMaterial>& Materials() const { return materials_; }
private:
    BlockModel Load(const std::filesystem::path& file);
    int Material(const std::filesystem::path& albedo, Vector3 emission, bool foliage, float roughness);
    std::map<std::string,BlockModel> models_;
    std::vector<BlockMaterial> materials_;
};

struct WorldBatch {
    Model model;
    int material;
    int fireIndex;
};

class BlockMeshBuilder {
public:
    explicit BlockMeshBuilder(const BlockLibrary& library) : library_(library) {}
    // Visibility mask is in model space. A zero rotation aligns it to the terrain grid.
    void Place(const BlockModel& block, Vector3 base, Vector3 scale={1,1,1},
               int quarterTurns=0, unsigned faces=AllFaces, Color tint=WHITE, int fireIndex=-1);
    std::vector<WorldBatch> Upload() const;

private:
    struct Geometry {
        std::vector<Vector3> positions, normals;
        std::vector<Vector2> uvs;
        std::vector<Color> colors;
    };
    const BlockLibrary& library_;
    std::map<std::pair<int,int>,Geometry> batches_;
};
