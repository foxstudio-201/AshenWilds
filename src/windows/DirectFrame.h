#pragma once
#include "DirectDraw.h"
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace ashen::dx {
struct Target { std::array<unsigned,8> colors{}; unsigned depth{}; };
struct Material {
    struct TextureBinding {
        unsigned unit{};
        bool hasVs{}, hasPs{};
        ShaderStage::ImageSlot vsSlot{}, psSlot{};
    };
    struct UniformBinding {
        int textureIndex{-1};
        const ShaderStage::Field* vsField{};
        const ShaderStage::Field* psField{};
    };
    explicit Material(Renderer& renderer) : pipeline(renderer) {}
    DirectDraw pipeline;
    const ShaderStage::Field* offscreenField{};
    const ShaderStage::Field* windowHeightField{};
    std::vector<TextureBinding> textures;
    std::vector<UniformBinding> bindings;
    std::unordered_map<std::string, int, StringHash, std::equal_to<>> locations;
};

class Frame {
public:
    explicit Frame(Renderer& renderer) : device(renderer), images(renderer), materials(1) {}
    Renderer& device;
    Images images;
    unsigned NewMaterial(const std::filesystem::path& vertex, const std::filesystem::path& pixel);
    int Location(unsigned id, std::string_view name);
    void Constant(unsigned id, int location, const void* data, size_t size, size_t count = 1);
    void Draw(unsigned program, const VertexArray& vertices, UINT first, UINT count, UINT instances, bool indexed,
              D3D11_PRIMITIVE_TOPOLOGY topology);
    void BindTargets(unsigned framebuffer, unsigned colors);
    void Clear(const float rgba[4]);
    void ClearDepthRegion(const D3D11_RECT& rect);
    UINT NewBuffer(const void* data, UINT bytes, bool indices);
    UINT Stream(UINT& buffer, UINT& capacity, const void* data, UINT bytes);
    UINT StreamAppend(UINT& buffer, UINT& capacity, UINT& cursor, const void* data, UINT bytes, UINT stride, UINT& firstElement, UINT minArena = 2097152u);
    void UpdateBuffer(UINT buffer, UINT offset, const void* data, UINT bytes);
    std::vector<std::unique_ptr<Material>> materials;
    std::vector<ComPtr<ID3D11Buffer>> buffers{nullptr};
    std::vector<unsigned> freeBuffers;
    std::unordered_map<unsigned, Target> targets;
    Material& AtMaterial(unsigned id) { return *materials.at(id); }
    ID3D11Buffer* AtBuffer(unsigned id) const { return id < buffers.size() ? buffers[id].Get() : nullptr; }
    std::array<unsigned,32> units{};
    std::array<ID3D11Buffer*,16> defaults{};
    unsigned boundTarget{}, drawBuffers{1}, next{1};
    uint64_t bufferEpoch{1};
};
}
