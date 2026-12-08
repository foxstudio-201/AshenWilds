#include "DirectImages.h"
#include <algorithm>

namespace ashen::dx {
unsigned Images::Store(Image image) {
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    desc.MaxAnisotropy = 1;
    desc.MaxLOD = D3D11_FLOAT32_MAX;
    unsigned id = 0;
    if (!freeIds_.empty()) {
        id = freeIds_.back();
        freeIds_.pop_back();
        images_[id] = std::move(image);
    } else {
        id = static_cast<unsigned>(images_.size());
        images_.push_back(std::move(image));
    }
    try { SetSampling(id, desc); } catch (...) { Remove(id); throw; }
    return id;
}

unsigned Images::Add2D(UINT width, UINT height, DXGI_FORMAT format, std::span<const D3D11_SUBRESOURCE_DATA> mipmaps,
                       bool renderable, bool generateMips) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = generateMips ? 0u : std::max(1u, static_cast<UINT>(mipmaps.size()));
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (renderable || generateMips) desc.BindFlags |= D3D11_BIND_RENDER_TARGET;
    if (generateMips) desc.MiscFlags |= D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> tex;
    Check(renderer_.raster->CreateTexture2D(&desc, generateMips || mipmaps.empty() ? nullptr : mipmaps.data(), &tex),
          "Create material texture");
    unsigned id = Import(tex.Get());
    if (generateMips && !mipmaps.empty()) {
        renderer_.context->UpdateSubresource(tex.Get(), 0, nullptr, mipmaps[0].pSysMem, mipmaps[0].SysMemPitch, 0);
        renderer_.context->GenerateMips(Get(id)->view.Get());
    }
    return id;
}

unsigned Images::Import(ID3D11Texture2D* texture) {
    Image image;
    image.resource = texture;
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.BindFlags & D3D11_BIND_SHADER_RESOURCE)
        Check(renderer_.raster->CreateShaderResourceView(texture, nullptr, &image.view), "Create material texture view");
    if (desc.BindFlags & D3D11_BIND_RENDER_TARGET)
        Check(renderer_.raster->CreateRenderTargetView(texture, nullptr, &image.color), "Create color attachment");
    return Store(std::move(image));
}

unsigned Images::AddDepth(UINT width, UINT height) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R32_TYPELESS;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> tex;
    Check(renderer_.raster->CreateTexture2D(&desc, nullptr, &tex), "Create sampled depth texture");
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    Image image;
    image.resource = tex;
    Check(renderer_.raster->CreateDepthStencilView(tex.Get(), &dsv, &image.depth), "Create depth attachment");
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels = 1;
    Check(renderer_.raster->CreateShaderResourceView(tex.Get(), &srv, &image.view), "Create depth sampling view");
    return Store(std::move(image));
}

unsigned Images::AddVolume(UINT size, const void* density) {
    D3D11_TEXTURE3D_DESC desc{};
    desc.Width = desc.Height = desc.Depth = size;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA data{density, size, size * size};
    ComPtr<ID3D11Texture3D> texture;
    Check(renderer_.raster->CreateTexture3D(&desc, &data, &texture), "Create cloud volume");
    Image image;
    image.resource = texture;
    Check(renderer_.raster->CreateShaderResourceView(texture.Get(), nullptr, &image.view), "Create cloud volume view");
    unsigned id = Store(std::move(image));
    auto sampler = Get(id)->sampling;
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    SetSampling(id, sampler);
    return id;
}

void Images::SetSampling(unsigned id, const D3D11_SAMPLER_DESC& desc) {
    auto* image = Get(id);
    if (!image) return;
    ComPtr<ID3D11SamplerState> sampler;
    Check(renderer_.raster->CreateSamplerState(&desc, &sampler), "Create texture sampler");
    image->sampling = desc;
    image->sampler = std::move(sampler);
}
}
