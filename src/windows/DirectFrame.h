#pragma once
#include "DirectDraw.h"
#include <memory>
#include <vector>

namespace ashen::dx {
struct Target { std::array<unsigned,8> colors{}; unsigned depth{}; };
struct Material {
    explicit Material(Renderer& renderer) : pipeline(renderer) {}
    DirectDraw pipeline;
    std::vector<std::string> uniforms;
    std::unordered_map<std::string,int> locations;
    std::unordered_map<std::string,unsigned> textureUnits;
};

class Frame {
public:
    explicit Frame(Renderer& renderer) : device(renderer), images(renderer) {}
    Renderer& device;
    Images images;
    unsigned NewMaterial(const std::filesystem::path& vertex, const std::filesystem::path& pixel);
    int Location(unsigned id, const std::string& name);
    void Constant(unsigned id, int location, const void* data, size_t size, size_t count = 1);
    void Draw(unsigned program, const VertexArray& vertices, UINT first, UINT count, UINT instances, bool indexed,
              D3D11_PRIMITIVE_TOPOLOGY topology);
    void BindTargets(unsigned framebuffer, unsigned colors);
    void Clear(const float rgba[4]);
    void ClearDepthRegion(const D3D11_RECT& rect);
    UINT NewBuffer(const void* data, UINT bytes, bool indices);
    UINT Stream(UINT& buffer, UINT& capacity, const void* data, UINT bytes);
    void UpdateBuffer(UINT buffer, UINT offset, const void* data, UINT bytes);
    std::unordered_map<unsigned, Material> materials;
    std::unordered_map<unsigned, ComPtr<ID3D11Buffer>> buffers;
    std::unordered_map<unsigned, Target> targets;
    std::array<unsigned,32> units{};
    std::array<ID3D11Buffer*,16> defaults{};
    unsigned boundTarget{}, drawBuffers{1}, next{1};
};
}
