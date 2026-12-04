#pragma once
#include "DirectRenderer.h"
#include <filesystem>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace ashen::dx {
class ShaderStage {
public:
    void Load(ID3D11Device* device, const std::filesystem::path& bytecode, bool vertex);
    bool HasConstant(const std::string& name) const;
    bool HasTexture(const std::string& name) const;
    void Set(const std::string& name, const void* value, size_t elementSize, size_t elements = 1);
    void Bind(ID3D11DeviceContext* context);
    void BindImage(ID3D11DeviceContext* context, const std::string& name, ID3D11ShaderResourceView* image,
                   ID3D11SamplerState* sampler) const;
    ComPtr<ID3D11InputLayout> Layout(ID3D11Device* device, std::span<const D3D11_INPUT_ELEMENT_DESC> attributes) const;
    const std::vector<UINT>& Inputs() const { return inputs_; }
private:
    struct Field { UINT offset, size, stride, elements; };
    struct ImageSlot { UINT texture, sampler; };
    bool vertex_{}, changed_{};
    UINT constantSlot_{};
    std::vector<char> code_;
    std::vector<UINT> inputs_;
    std::unordered_map<std::string, Field> fields_;
    std::unordered_map<std::string, ImageSlot> textures_;
    std::vector<unsigned char> values_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11Buffer> constants_;
};
}
