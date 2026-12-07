#pragma once
#include <span>

namespace gfx {
bool SupportsDepthRegionClear();
void ClearDepthRegion(int x,int y,int width,int height);
struct Fence;
Fence* InsertFence();
bool Ready(Fence*);
void Release(Fence*);
// Consecutive terrain arrays may share the material and all fixed draw state.
void Ranges(std::span<const int> starts, std::span<const int> counts, bool indexed, bool sameMaterial);
void CopyPositions(unsigned from, unsigned to, int bytes);
unsigned Volume(int size, const unsigned char* data);
void UseVolume(unsigned id);
void RemoveVolume(unsigned id);
void MipLimit(unsigned id, int last);
}
