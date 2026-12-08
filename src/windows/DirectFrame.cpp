#include "DirectFrame.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace ashen::dx {
unsigned Frame::NewMaterial(const std::filesystem::path& vertex, const std::filesystem::path& pixel) {
    auto material = std::make_unique<Material>(device);
    material->pipeline.Load(vertex, pixel);
    material->offscreenField = material->pipeline.vs.FindConstant("ashenOffscreen");
    material->windowHeightField = material->pipeline.ps.FindConstant("ashenWindowHeight");
    unsigned id = static_cast<unsigned>(materials.size());
    materials.push_back(std::move(material));
    return id;
}

int Frame::Location(unsigned id, std::string_view name) {
    auto& material = AtMaterial(id);
    if (auto found = material.locations.find(name); found != material.locations.end()) return found->second;
    const auto& pipeline = material.pipeline;
    const auto* vsTex = pipeline.vs.FindTexture(name);
    const auto* psTex = pipeline.ps.FindTexture(name);
    if (vsTex || psTex) {
        int texIdx = static_cast<int>(material.textures.size());
        Material::TextureBinding tex{};
        if (vsTex) { tex.hasVs = true; tex.vsSlot = *vsTex; }
        if (psTex) { tex.hasPs = true; tex.psSlot = *psTex; }
        material.textures.push_back(tex);
        int loc = static_cast<int>(material.bindings.size());
        material.bindings.push_back({texIdx, nullptr, nullptr});
        material.locations.emplace(std::string(name), loc);
        return loc;
    }
    const auto* vsField = pipeline.vs.FindConstant(name);
    const auto* psField = pipeline.ps.FindConstant(name);
    if (!vsField && !psField) {
        material.locations.emplace(std::string(name), -1);
        return -1;
    }
    int loc = static_cast<int>(material.bindings.size());
    material.bindings.push_back({-1, vsField, psField});
    material.locations.emplace(std::string(name), loc);
    return loc;
}

void Frame::Constant(unsigned id, int location, const void* data, size_t size, size_t count) {
    if (location < 0) return;
    auto& material = AtMaterial(id);
    const auto& binding = material.bindings.at(location);
    if (binding.textureIndex >= 0) {
        if (size != sizeof(int) || count != 1) throw std::runtime_error("Invalid texture unit");
        auto unit = *static_cast<const int*>(data);
        if (unit < 0 || unsigned(unit) >= units.size()) throw std::runtime_error("Texture unit outside range");
        material.textures[binding.textureIndex].unit = static_cast<unsigned>(unit);
        return;
    }
    if (binding.vsField) material.pipeline.vs.SetField(*binding.vsField, data, size, count);
    if (binding.psField) material.pipeline.ps.SetField(*binding.psField, data, size, count);
}

void Frame::Draw(unsigned program, const VertexArray& vertices, UINT first, UINT count, UINT instances,
                 bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology) {
    auto& material = AtMaterial(program);
    auto& pipeline = material.pipeline;
    int offscreen = boundTarget != 0;
    float height = offscreen ? 0.0f : float(device.Height());
    if (material.offscreenField) pipeline.vs.SetField(*material.offscreenField, &offscreen, sizeof(offscreen));
    if (material.windowHeightField) pipeline.ps.SetField(*material.windowHeightField, &height, sizeof(height));
    auto* ctx = device.context.Get();
    for (const auto& tex : material.textures) {
        auto* image = images.Get(units[tex.unit]);
        auto* view = image ? image->view.Get() : nullptr;
        auto* sampler = image ? image->sampler.Get() : nullptr;
        if (tex.hasVs) {
            if (tex.vsSlot.texture >= device.lastVsSrv.size() || device.lastVsSrv[tex.vsSlot.texture] != view) {
                ctx->VSSetShaderResources(tex.vsSlot.texture, 1, &view);
                if (tex.vsSlot.texture < device.lastVsSrv.size()) device.lastVsSrv[tex.vsSlot.texture] = view;
            }
            if (tex.vsSlot.sampler != UINT_MAX && (tex.vsSlot.sampler >= device.lastVsSamp.size() || device.lastVsSamp[tex.vsSlot.sampler] != sampler)) {
                ctx->VSSetSamplers(tex.vsSlot.sampler, 1, &sampler);
                if (tex.vsSlot.sampler < device.lastVsSamp.size()) device.lastVsSamp[tex.vsSlot.sampler] = sampler;
            }
        }
        if (tex.hasPs) {
            if (tex.psSlot.texture >= device.lastPsSrv.size() || device.lastPsSrv[tex.psSlot.texture] != view) {
                ctx->PSSetShaderResources(tex.psSlot.texture, 1, &view);
                if (tex.psSlot.texture < device.lastPsSrv.size()) device.lastPsSrv[tex.psSlot.texture] = view;
            }
            if (tex.psSlot.sampler != UINT_MAX && (tex.psSlot.sampler >= device.lastPsSamp.size() || device.lastPsSamp[tex.psSlot.sampler] != sampler)) {
                ctx->PSSetSamplers(tex.psSlot.sampler, 1, &sampler);
                if (tex.psSlot.sampler < device.lastPsSamp.size()) device.lastPsSamp[tex.psSlot.sampler] = sampler;
            }
        }
    }
    pipeline.Vertices(vertices, buffers, defaults, bufferEpoch);
    pipeline.Draw(first, count, instances, indexed, topology);
}

void Frame::BindTargets(unsigned framebuffer, unsigned colors) {
    boundTarget = framebuffer;
    drawBuffers = colors;
    device.ClearTextureBindings();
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
    unsigned id = 0;
    if (!freeBuffers.empty()) {
        id = freeBuffers.back();
        freeBuffers.pop_back();
        buffers[id] = std::move(buffer);
    } else {
        id = static_cast<unsigned>(buffers.size());
        buffers.push_back(std::move(buffer));
    }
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
        if (!id) {
            if (!freeBuffers.empty()) { id = freeBuffers.back(); freeBuffers.pop_back(); buffers[id] = std::move(buffer); }
            else { id = static_cast<unsigned>(buffers.size()); buffers.push_back(std::move(buffer)); }
        } else {
            buffers[id] = std::move(buffer);
        }
        capacity = desc.ByteWidth;
        ++bufferEpoch;
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    auto* buffer = buffers[id].Get();
    Check(device.context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapping),"Map streaming geometry");
    std::memcpy(mapping.pData,data,bytes);
    device.context->Unmap(buffer,0);
    return id;
}

UINT Frame::StreamAppend(UINT& id, UINT& capacity, UINT& cursor, const void* data, UINT bytes, UINT stride, UINT& firstElement, UINT minArena) {
    const UINT minCapacity = std::max<UINT>(minArena, std::bit_ceil(bytes) * 4u);
    bool discard = false;
    if (minCapacity > capacity) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = (minCapacity + stride - 1) / stride * stride;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        ComPtr<ID3D11Buffer> buffer;
        Check(device.raster->CreateBuffer(&desc, nullptr, &buffer), "Allocate ring streaming geometry");
        if (!id) {
            if (!freeBuffers.empty()) { id = freeBuffers.back(); freeBuffers.pop_back(); buffers[id] = std::move(buffer); }
            else { id = static_cast<unsigned>(buffers.size()); buffers.push_back(std::move(buffer)); }
        } else {
            buffers[id] = std::move(buffer);
        }
        capacity = desc.ByteWidth;
        cursor = 0;
        discard = true;
        ++bufferEpoch;
    } else if (cursor + bytes > capacity) {
        cursor = 0;
        discard = true;
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    auto* buffer = buffers[id].Get();
    Check(device.context->Map(buffer, 0, discard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &mapping),
          "Map ring streaming geometry");
    std::memcpy(static_cast<char*>(mapping.pData) + cursor, data, bytes);
    device.context->Unmap(buffer, 0);
    firstElement = cursor / stride;
    cursor += (bytes + stride - 1) / stride * stride;
    return id;
}
}
