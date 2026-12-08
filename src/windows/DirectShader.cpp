#include "DirectShader.h"
#include <d3dcompiler.h>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace ashen::dx {
void ShaderStage::Load(ID3D11Device* device, const std::filesystem::path& path, bool vertex) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot load Direct3D shader " + path.string());
    code_ = {std::istreambuf_iterator<char>(file), {}};
    vertex_ = vertex;
    auto bytes = code_.data();
    auto size = code_.size();
    if (vertex) Check(device->CreateVertexShader(bytes, size, nullptr, &vs_), "Create vertex shader");
    else Check(device->CreatePixelShader(bytes, size, nullptr, &ps_), "Create pixel shader");
    ComPtr<ID3D11ShaderReflection> reflection;
    Check(D3DReflect(bytes, size, IID_PPV_ARGS(&reflection)), "Reflect shader bytecode");
    D3D11_SHADER_DESC desc{};
    Check(reflection->GetDesc(&desc), "Read shader interface");
    if (vertex) {
        for (UINT i = 0; i < desc.InputParameters; ++i) {
            D3D11_SIGNATURE_PARAMETER_DESC input{};
            Check(reflection->GetInputParameterDesc(i, &input), "Read vertex semantic");
            if (input.SystemValueType == D3D_NAME_UNDEFINED) {
                if (std::string_view(input.SemanticName) != "TEXCOORD") throw std::runtime_error("Unexpected vertex input semantic");
                inputs_.push_back(input.SemanticIndex);
            }
        }
    }
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC resource{};
        Check(reflection->GetResourceBindingDesc(i, &resource), "Read shader binding");
        if (resource.Type == D3D_SIT_TEXTURE) {
            D3D11_SHADER_INPUT_BIND_DESC sampler{};
            std::string samplerName = "_" + std::string(resource.Name) + "_sampler";
            UINT slot = UINT_MAX;
            if (SUCCEEDED(reflection->GetResourceBindingDescByName(samplerName.c_str(), &sampler))) slot = sampler.BindPoint;
            textures_.emplace(resource.Name, ImageSlot{resource.BindPoint, slot});
        }
        if (resource.Type != D3D_SIT_CBUFFER) continue;
        if (constants_) throw std::runtime_error("Unexpected second uniform buffer in " + path.string());
        auto* buffer = reflection->GetConstantBufferByName(resource.Name);
        D3D11_SHADER_BUFFER_DESC layout{};
        Check(buffer->GetDesc(&layout), "Read uniform buffer");
        for (UINT j = 0; j < layout.Variables; ++j) {
            auto* variable = buffer->GetVariableByIndex(j);
            D3D11_SHADER_VARIABLE_DESC var{};
            D3D11_SHADER_TYPE_DESC type{};
            Check(variable->GetDesc(&var), "Read uniform field");
            Check(variable->GetType()->GetDesc(&type), "Read uniform type");
            UINT elements = type.Elements ? type.Elements : 1;
            UINT stride = type.Elements ? ((var.Size + 15) / 16 * 16) / elements : var.Size;
            fields_.emplace(var.Name, Field{var.StartOffset, var.Size, stride, elements});
        }
        values_.resize(layout.Size);
        D3D11_BUFFER_DESC gpu{};
        gpu.ByteWidth = layout.Size;
        gpu.Usage = D3D11_USAGE_DYNAMIC;
        gpu.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        gpu.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Check(device->CreateBuffer(&gpu, nullptr, &constants_), "Allocate shader constants");
        constantSlot_ = resource.BindPoint;
        changed_ = true;
    }
}

bool ShaderStage::HasConstant(std::string_view name) const { return fields_.contains(name); }
bool ShaderStage::HasTexture(std::string_view name) const { return textures_.contains(name); }

const ShaderStage::Field* ShaderStage::FindConstant(std::string_view name) const {
    auto found = fields_.find(name);
    return found == fields_.end() ? nullptr : &found->second;
}

const ShaderStage::ImageSlot* ShaderStage::FindTexture(std::string_view name) const {
    auto found = textures_.find(name);
    return found == textures_.end() ? nullptr : &found->second;
}

void ShaderStage::SetField(const Field& field, const void* value, size_t size, size_t count) {
    if (!count || count > field.elements || size > field.stride || (count - 1) * field.stride + size > field.size)
        throw std::runtime_error("Uniform size mismatch");
    auto* data = static_cast<const unsigned char*>(value);
    for (size_t i = 0; i < count; ++i) {
        auto* dest = values_.data() + field.offset + i * field.stride;
        if (std::memcmp(dest, data + i * size, size)) {
            std::memcpy(dest, data + i * size, size);
            changed_ = true;
        }
    }
}

void ShaderStage::Set(std::string_view name, const void* value, size_t size, size_t count) {
    if (const auto* field = FindConstant(name)) SetField(*field, value, size, count);
}

void ShaderStage::Bind(ID3D11DeviceContext* context) {
    if (changed_) {
        D3D11_MAPPED_SUBRESOURCE mapping{};
        Check(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping), "Map shader constants");
        std::memcpy(mapping.pData, values_.data(), values_.size());
        context->Unmap(constants_.Get(), 0);
        changed_ = false;
    }
    if (vertex_) {
        context->VSSetShader(vs_.Get(), nullptr, 0);
        if (constants_) context->VSSetConstantBuffers(constantSlot_, 1, constants_.GetAddressOf());
    } else {
        context->PSSetShader(ps_.Get(), nullptr, 0);
        if (constants_) context->PSSetConstantBuffers(constantSlot_, 1, constants_.GetAddressOf());
    }
}

void ShaderStage::Bind(Renderer& renderer) {
    auto* context = renderer.context.Get();
    if (changed_) {
        D3D11_MAPPED_SUBRESOURCE mapping{};
        Check(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping), "Map shader constants");
        std::memcpy(mapping.pData, values_.data(), values_.size());
        context->Unmap(constants_.Get(), 0);
        changed_ = false;
    }
    if (vertex_) {
        if (renderer.lastVs != vs_.Get()) {
            context->VSSetShader(vs_.Get(), nullptr, 0);
            renderer.lastVs = vs_.Get();
        }
        if (constants_ && (constantSlot_ >= renderer.lastVsCb.size() || renderer.lastVsCb[constantSlot_] != constants_.Get())) {
            context->VSSetConstantBuffers(constantSlot_, 1, constants_.GetAddressOf());
            if (constantSlot_ < renderer.lastVsCb.size()) renderer.lastVsCb[constantSlot_] = constants_.Get();
        }
    } else {
        if (renderer.lastPs != ps_.Get()) {
            context->PSSetShader(ps_.Get(), nullptr, 0);
            renderer.lastPs = ps_.Get();
        }
        if (constants_ && (constantSlot_ >= renderer.lastPsCb.size() || renderer.lastPsCb[constantSlot_] != constants_.Get())) {
            context->PSSetConstantBuffers(constantSlot_, 1, constants_.GetAddressOf());
            if (constantSlot_ < renderer.lastPsCb.size()) renderer.lastPsCb[constantSlot_] = constants_.Get();
        }
    }
}

void ShaderStage::BindSlot(ID3D11DeviceContext* context, ImageSlot slot, ID3D11ShaderResourceView* view,
                           ID3D11SamplerState* sampler) const {
    if (vertex_) {
        context->VSSetShaderResources(slot.texture, 1, &view);
        if (slot.sampler != UINT_MAX) context->VSSetSamplers(slot.sampler, 1, &sampler);
    } else {
        context->PSSetShaderResources(slot.texture, 1, &view);
        if (slot.sampler != UINT_MAX) context->PSSetSamplers(slot.sampler, 1, &sampler);
    }
}

void ShaderStage::BindImage(ID3D11DeviceContext* context, std::string_view name, ID3D11ShaderResourceView* view,
                            ID3D11SamplerState* sampler) const {
    if (const auto* slot = FindTexture(name)) BindSlot(context, *slot, view, sampler);
}

ComPtr<ID3D11InputLayout> ShaderStage::Layout(ID3D11Device* device, std::span<const D3D11_INPUT_ELEMENT_DESC> attrs) const {
    ComPtr<ID3D11InputLayout> layout;
    Check(device->CreateInputLayout(attrs.data(), static_cast<UINT>(attrs.size()), code_.data(), code_.size(), &layout),
          "Create vertex layout");
    return layout;
}
}
