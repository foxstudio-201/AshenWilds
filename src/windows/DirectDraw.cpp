#include "DirectDraw.h"

namespace ashen::dx {
DirectDraw::DirectDraw(Renderer& renderer) : renderer_(renderer) {}

void DirectDraw::Load(const std::filesystem::path& vertex, const std::filesystem::path& pixel) {
    vs.Load(renderer_.raster.Get(), vertex, true);
    ps.Load(renderer_.raster.Get(), pixel, false);
}

void DirectDraw::Vertices(const VertexArray& array, const std::unordered_map<UINT,ComPtr<ID3D11Buffer>>& buffers,
                          const std::array<ID3D11Buffer*,16>& defaults) {
    std::array<ID3D11Buffer*,16> streams{};
    std::array<UINT,16> strides{}, offsets{};
    std::array<D3D11_INPUT_ELEMENT_DESC,16> desc{};
    LayoutKey key{};
    UINT count = 0;
    for (UINT slot : vs.Inputs()) {
        const auto& attr = array.attributes.at(slot);
        auto it = buffers.find(attr.buffer);
        bool active = attr.enabled && it != buffers.end();
        streams[slot] = active ? it->second.Get() : defaults[slot];
        strides[slot] = active ? attr.stride : 0;
        offsets[slot] = active ? attr.offset : 0;
        auto fmt = active ? attr.format : DXGI_FORMAT_R32G32B32A32_FLOAT;
        UINT divisor = active ? attr.divisor : 0;
        key[slot] = {fmt, divisor};
        desc[count++] = {"TEXCOORD", slot, fmt, slot, 0,
                         divisor ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, divisor};
    }
    auto layout = layouts_.find(key);
    if (layout == layouts_.end()) {
        auto native = vs.Layout(renderer_.raster.Get(), {desc.data(), count});
        layout = layouts_.emplace(key, std::move(native)).first;
    }
    auto* context = renderer_.context.Get();
    context->IASetInputLayout(layout->second.Get());
    context->IASetVertexBuffers(0, static_cast<UINT>(streams.size()), streams.data(), strides.data(), offsets.data());
    auto indices = buffers.find(array.indices);
    context->IASetIndexBuffer(indices != buffers.end() ? indices->second.Get() : nullptr, DXGI_FORMAT_R16_UINT, 0);
}

void DirectDraw::Draw(UINT offset, UINT count, UINT instances, bool indexed, D3D11_PRIMITIVE_TOPOLOGY topology) {
    auto* context = renderer_.context.Get();
    vs.Bind(context);
    ps.Bind(context);
    context->IASetPrimitiveTopology(topology);
    if (indexed) context->DrawIndexedInstanced(count, instances, offset, 0, 0);
    else context->DrawInstanced(count, instances, offset, 0);
}
}
