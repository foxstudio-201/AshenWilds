#include "DirectFrame.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace ashen::dx {
unsigned Frame::NewMaterial(const std::filesystem::path& vertex, const std::filesystem::path& pixel) {
    Material material(device);
    material.pipeline.Load(vertex, pixel);
    unsigned id = next++;
    materials.emplace(id, std::move(material));
    return id;
}

int Frame::Location(unsigned id, const std::string& name) {
    auto& material = materials.at(id);
    auto& pipeline = material.pipeline;
    if (pipeline.vs.HasTexture(name) || pipeline.ps.HasTexture(name)) material.textureUnits.try_emplace(name, 0);
    else if (!pipeline.vs.HasConstant(name) && !pipeline.ps.HasConstant(name)) return -1;
    auto it = std::find(material.uniforms.begin(), material.uniforms.end(), name);
    auto result = int(it - material.uniforms.begin());
    if (it == material.uniforms.end()) material.uniforms.push_back(name);
    return result;
}

void Frame::Constant(unsigned id, int location, const void* data, size_t size, size_t count) {
    if (location < 0) return;
    auto& material = materials.at(id);
    const auto& name = material.uniforms.at(location);
    auto texture = material.textureUnits.find(name);
    if (texture != material.textureUnits.end()) {
        if (size != sizeof(int) || count != 1) throw std::runtime_error("Invalid texture unit for " + name);
        auto unit = *static_cast<const int*>(data);
        if (unit < 0 || unsigned(unit) >= units.size()) throw std::runtime_error("Texture unit outside range");
        texture->second = static_cast<unsigned>(unit);
        return;
    }
    material.pipeline.vs.Set(name, data, size, count);
    material.pipeline.ps.Set(name, data, size, count);
}

void Frame::Draw(unsigned program, const VertexArray& vertices, UINT first, UINT count, UINT instances,
                 bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology) {
    auto& material = materials.at(program);
    auto& pipeline = material.pipeline;
    int offscreen = boundTarget != 0;
    float height = offscreen ? 0.0f : float(device.Height());
    pipeline.vs.Set("ashenOffscreen", &offscreen, sizeof(offscreen));
    pipeline.ps.Set("ashenWindowHeight", &height, sizeof(height));
    for (auto& [name, unit] : material.textureUnits) {
        auto* image = images.Get(units.at(unit));
        auto* view = image ? image->view.Get() : nullptr;
        auto* sampler = image ? image->sampler.Get() : nullptr;
        pipeline.vs.BindImage(device.context.Get(), name, view, sampler);
        pipeline.ps.BindImage(device.context.Get(), name, view, sampler);
    }
    pipeline.Vertices(vertices, buffers, defaults);
    pipeline.Draw(first, count, instances, indexed, topology);
}

void Frame::BindTargets(unsigned framebuffer, unsigned colors) {
    boundTarget = framebuffer;
    drawBuffers = colors;
    if (!framebuffer) {
        auto* color = device.Color();
        device.context->OMSetRenderTargets(1, &color, device.Depth());
        return;
    }
    const auto& target = targets.at(framebuffer);
    std::array<ID3D11RenderTargetView*,8> rtvs{};
    if (colors > rtvs.size()) throw std::runtime_error("Too many color attachments");
    for (unsigned i = 0; i < colors; ++i) {
        auto* image = images.Get(target.colors[i]);
        rtvs[i] = image ? image->color.Get() : nullptr;
    }
    auto* depth = images.Get(target.depth);
    device.context->OMSetRenderTargets(colors, rtvs.data(), depth ? depth->depth.Get() : nullptr);
}

void Frame::Clear(const float rgba[4]) {
    if (!boundTarget) {
        device.context->ClearRenderTargetView(device.Color(), rgba);
        device.context->ClearDepthStencilView(device.Depth(), D3D11_CLEAR_DEPTH, 1, 0);
        return;
    }
    auto& target = targets.at(boundTarget);
    for (unsigned i = 0; i < drawBuffers; ++i) {
        auto* image = images.Get(target.colors[i]);
        if (image && image->color) device.context->ClearRenderTargetView(image->color.Get(), rgba);
    }
    auto* depth = images.Get(target.depth);
    if (depth && depth->depth) device.context->ClearDepthStencilView(depth->depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
}

void Frame::ClearDepthRegion(const D3D11_RECT& rect) {
    const auto* depth=images.Get(targets.at(boundTarget).depth);
    constexpr float farDepth[4]{1,1,1,1};
    device.depthRectContext->ClearView(depth->depth.Get(),farDepth,&rect,1);
}

UINT Frame::NewBuffer(const void* data, UINT bytes, bool indices) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = indices ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA source{data};
    ComPtr<ID3D11Buffer> buffer;
    Check(device.raster->CreateBuffer(&desc, data ? &source : nullptr, &buffer), "Allocate geometry buffer");
    unsigned id = next++;
    buffers.emplace(id, std::move(buffer));
    return id;
}

void Frame::UpdateBuffer(UINT buffer, UINT offset, const void* data, UINT bytes) {
    D3D11_BOX region{offset, 0, 0, offset + bytes, 1, 1};
    device.context->UpdateSubresource(buffers.at(buffer).Get(), 0, &region, data, 0, 0);
}

UINT Frame::Stream(UINT& id, UINT& capacity, const void* data, UINT bytes) {
    if (bytes > capacity) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = std::bit_ceil(bytes);
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        ComPtr<ID3D11Buffer> buffer;
        Check(device.raster->CreateBuffer(&desc,nullptr,&buffer),"Allocate streaming geometry");
        if (!id) id = next++;
        buffers[id] = std::move(buffer);
        capacity = desc.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    auto* buffer = buffers.at(id).Get();
    Check(device.context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapping),"Map streaming geometry");
    std::memcpy(mapping.pData,data,bytes);
    device.context->Unmap(buffer,0);
    return id;
}
}
