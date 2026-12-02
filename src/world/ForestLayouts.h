#pragma once
#include "world/VoxelWorld.h"
#include <span>

namespace wilds {
struct ForestVoxel { signed char x,y,z,shape,dir; };
#include "../../assets/models/blocks/forest_layouts.inc"

inline constexpr std::span<const ForestVoxel> forestPatterns[]={oakPattern,pinePattern,firPattern,elderPattern,cherryPattern};
}
