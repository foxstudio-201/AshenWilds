#pragma once
#include "world/VoxelWorld.h"

namespace wilds {
struct KilnRecipe {Block raw,product;float seconds;};
inline constexpr KilnRecipe KilnRecipes[]={
    {RawMineral(0),CopperIngot,3.5f},
    {RawMineral(1),IronIngot,5.f}
};
constexpr const KilnRecipe* KilnRecipeFor(Block raw){
    for(const auto& recipe:KilnRecipes)if(recipe.raw==raw)return &recipe;
    return nullptr;
}
}
