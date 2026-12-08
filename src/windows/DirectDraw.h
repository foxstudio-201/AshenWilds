#pragma once
#include "DirectImages.h"
#include "DirectShader.h"
#include <array>
#include <cstdint>
#include <map>

namespace ashen::dx {
struct Attribute {
    UINT buffer{}, stride{}, offset{}, divisor{};
    DXGI_FORMAT format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    bool enabled{};
};
class DirectDraw;
struct VertexArray {
    std::array<Attribute,16> attributes{};
    UINT indices{};
    uint64_t version{1};
    mutable const DirectDraw* cachedPipeline{};
    mutable uint64_t cachedVersion{}, cachedEpoch{};
    mutable UINT maxSlots{};
    mutable ID3D11InputLayout* cachedLayout{};
    mutable ID3D11Buffer* cachedIndexBuffer{};
    mutable std::array<ID3D11Buffer*,16> cachedStreams{};
    mutable std::array<UINT,16> cachedStrides{}, cachedOffsets{};
};
class DirectDraw {
public:
    explicit DirectDraw(Renderer& renderer);
    void Load(const std::filesystem::path& vertex, const std::filesystem::path& pixel);
    ShaderStage vs, ps;
    void Vertices(const VertexArray& array, const std::vector<ComPtr<ID3D11Buffer>>& buffers,
                  const std::array<ID3D11Buffer*,16>& defaults, uint64_t bufferEpoch);
    void Draw(UINT offset, UINT count, UINT instances, bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology);
private:
    Renderer& renderer_;
    using LayoutKey = std::array<std::pair<UINT,UINT>,16>;
    std::map<LayoutKey,ComPtr<ID3D11InputLayout>> layouts_;
};
}
