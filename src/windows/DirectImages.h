#pragma once
#include "DirectRenderer.h"
#include <span>
#include <unordered_map>

namespace ashen::dx {
struct Image {
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11SamplerState> sampler;
    D3D11_SAMPLER_DESC sampling{};
};
class Images {
public:
    explicit Images(Renderer& renderer) : renderer_(renderer) {}
    unsigned Add2D(UINT width, UINT height, DXGI_FORMAT format, std::span<const D3D11_SUBRESOURCE_DATA> mipmaps,
                   bool renderable, bool generateMips = false);
    unsigned AddDepth(UINT width, UINT height);
    unsigned AddVolume(UINT size, const void* density);
    unsigned Import(ID3D11Texture2D* texture);
    Image* Get(unsigned id);
    void Remove(unsigned id) { images_.erase(id); }
    void SetSampling(unsigned id, const D3D11_SAMPLER_DESC& desc);
private:
    unsigned Store(Image image);
    Renderer& renderer_;
    std::unordered_map<unsigned, Image> images_;
    unsigned next_ = 1;
};
}
