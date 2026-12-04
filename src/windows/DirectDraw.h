#pragma once
#include "DirectImages.h"
#include "DirectShader.h"
#include <array>
#include <map>

namespace ashen::dx {
struct Attribute {
    UINT buffer{}, stride{}, offset{}, divisor{};
    DXGI_FORMAT format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    bool enabled{};
};
struct VertexArray {
    std::array<Attribute,16> attributes{};
    UINT indices{};
};
class DirectDraw {
public:
    explicit DirectDraw(Renderer& renderer);
    void Load(const std::filesystem::path& vertex, const std::filesystem::path& pixel);
    ShaderStage vs, ps;
    void Vertices(const VertexArray& array, const std::unordered_map<UINT,ComPtr<ID3D11Buffer>>& buffers,
                  const std::array<ID3D11Buffer*,16>& defaults);
    void Draw(UINT offset, UINT count, UINT instances, bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology);
private:
    Renderer& renderer_;
    using LayoutKey = std::array<std::pair<UINT,UINT>,16>;
    std::map<LayoutKey,ComPtr<ID3D11InputLayout>> layouts_;
};
}
