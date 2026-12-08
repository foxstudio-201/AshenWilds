#include "DirectDraw.h"
#include <algorithm>

namespace ashen::dx {
DirectDraw::DirectDraw(Renderer& renderer) : renderer_(renderer) {}

void DirectDraw::Load(const std::filesystem::path& vertex, const std::filesystem::path& pixel) {
    vs.Load(renderer_.raster.Get(), vertex, true);
    ps.Load(renderer_.raster.Get(), pixel, false);
}

void DirectDraw::Vertices(const VertexArray& array, const std::vector<ComPtr<ID3D11Buffer>>& buffers,
                          const std::array<ID3D11Buffer*,16>& defaults, uint64_t bufferEpoch) {
    if (array.cachedPipeline != this || array.cachedVersion != array.version || array.cachedEpoch != bufferEpoch) {
        array.cachedStreams.fill(nullptr);
        array.cachedStrides.fill(0);
        array.cachedOffsets.fill(0);
        std::array<D3D11_INPUT_ELEMENT_DESC,16> desc{};
        LayoutKey key{};
        UINT count = 0, maxSlot = 0;
        for (UINT slot : vs.Inputs()) {
            const auto& attr = array.attributes[slot];
            ID3D11Buffer* resolved = (attr.enabled && attr.buffer && attr.buffer < buffers.size()) ? buffers[attr.buffer].Get() : nullptr;
            bool active = resolved != nullptr;
            auto fmt = active ? attr.format : DXGI_FORMAT_R32G32B32A32_FLOAT;
            UINT divisor = active ? attr.divisor : 0;
            key[slot] = {fmt, divisor};
            desc[count++] = {"TEXCOORD", slot, fmt, slot, 0,
                             divisor ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, divisor};
            maxSlot = std::max(maxSlot, slot + 1);
        }
        for (UINT slot = 0; slot < maxSlot; ++slot) {
            const auto& attr = array.attributes[slot];
            ID3D11Buffer* resolved = (attr.enabled && attr.buffer && attr.buffer < buffers.size()) ? buffers[attr.buffer].Get() : nullptr;
            bool active = resolved != nullptr;
            array.cachedStreams[slot] = active ? resolved : defaults[slot];
            array.cachedStrides[slot] = active ? attr.stride : 0;
            array.cachedOffsets[slot] = active ? attr.offset : 0;
        }
        auto layout = layouts_.find(key);
        if (layout == layouts_.end()) {
            auto native = vs.Layout(renderer_.raster.Get(), {desc.data(), count});
            layout = layouts_.emplace(key, std::move(native)).first;
        }
        array.cachedLayout = layout->second.Get();
        array.cachedIndexBuffer = (array.indices && array.indices < buffers.size()) ? buffers[array.indices].Get() : nullptr;
        array.maxSlots = maxSlot;
        array.cachedPipeline = this;
        array.cachedVersion = array.version;
        array.cachedEpoch = bufferEpoch;
    }
    auto* context = renderer_.context.Get();
    if (renderer_.lastLayout != array.cachedLayout) {
        context->IASetInputLayout(array.cachedLayout);
        renderer_.lastLayout = array.cachedLayout;
    }
    if (array.maxSlots) {
        context->IASetVertexBuffers(0, array.maxSlots, array.cachedStreams.data(), array.cachedStrides.data(), array.cachedOffsets.data());
    }
    if (!renderer_.hasIndexBinding || renderer_.lastIndexBuffer != array.cachedIndexBuffer) {
        context->IASetIndexBuffer(array.cachedIndexBuffer, DXGI_FORMAT_R16_UINT, 0);
        renderer_.lastIndexBuffer = array.cachedIndexBuffer;
        renderer_.hasIndexBinding = true;
    }
}

void DirectDraw::Draw(UINT offset, UINT count, UINT instances, bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology) {
    auto* context = renderer_.context.Get();
    vs.Bind(renderer_);
    ps.Bind(renderer_);
    if (renderer_.lastTopology != topology) {
        context->IASetPrimitiveTopology(topology);
        renderer_.lastTopology = topology;
    }
    if (indexed) context->DrawIndexedInstanced(count, instances, offset, 0, 0);
    else context->DrawInstanced(count, instances, offset, 0);
}
}
