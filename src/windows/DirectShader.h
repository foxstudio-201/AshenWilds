#pragma once
#include "DirectRenderer.h"
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ashen::dx {
struct StringHash {
    using is_transparent = void;
    size_t operator()(std::string_view value) const noexcept { return std::hash<std::string_view>{}(value); }
};

class ShaderStage {
public:
    struct Field { UINT offset, size, stride, elements; };
    struct ImageSlot { UINT texture, sampler; };
    void Load(ID3D11Device* device, const std::filesystem::path& bytecode, bool vertex);
    bool HasConstant(std::string_view name) const;
    bool HasTexture(std::string_view name) const;
    const Field* FindConstant(std::string_view name) const;
    const ImageSlot* FindTexture(std::string_view name) const;
    void Set(std::string_view name, const void* value, size_t elementSize, size_t elements = 1);
    void SetField(const Field& field, const void* value, size_t elementSize, size_t elements = 1);
    void Bind(Renderer& renderer);
    void Bind(ID3D11DeviceContext* context);
    void BindImage(ID3D11DeviceContext* context, std::string_view name, ID3D11ShaderResourceView* image,
                   ID3D11SamplerState* sampler) const;
    void BindSlot(ID3D11DeviceContext* context, ImageSlot slot, ID3D11ShaderResourceView* image,
                  ID3D11SamplerState* sampler) const;
    ComPtr<ID3D11InputLayout> Layout(ID3D11Device* device, std::span<const D3D11_INPUT_ELEMENT_DESC> attributes) const;
    const std::vector<UINT>& Inputs() const { return inputs_; }
private:
    bool vertex_{}, changed_{};
    UINT constantSlot_{};
    std::vector<char> code_;
    std::vector<UINT> inputs_;
    std::unordered_map<std::string, Field, StringHash, std::equal_to<>> fields_;
    std::unordered_map<std::string, ImageSlot, StringHash, std::equal_to<>> textures_;
    std::vector<unsigned char> values_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11Buffer> constants_;
};
}
