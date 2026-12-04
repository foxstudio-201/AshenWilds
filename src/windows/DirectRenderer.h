#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11on12.h>
#include <d3d11_2.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <array>

namespace ashen::dx {
using Microsoft::WRL::ComPtr;
void Check(HRESULT result, const char* operation);

class Renderer {
public:
    Renderer() = default;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    ~Renderer();
    void Open(HWND window);
    void BeginFrame();
    void Present(bool vsync);
    void WaitIdle();
    ID3D11RenderTargetView* Color() const;
    ID3D11DepthStencilView* Depth() const { return depth_.Get(); }
    ID3D11Texture2D* BackBuffer() const;
    UINT Width() const { return width_; }
    UINT Height() const { return height_; }
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D11Device> raster;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11DeviceContext1> depthRectContext;
    ComPtr<ID3D11On12Device> bridge;
private:
    void AllocateTargets();
    void ReleaseFrame();
    void Resize(UINT width, UINT height);
    HWND window_{};
    UINT width_{}, height_{}, index_{};
    bool acquired_{}, tearing_{};
    UINT64 sequence_{};
    HANDLE event_{};
    ComPtr<IDXGISwapChain3> swap_;
    ComPtr<ID3D12Fence> fence_;
    std::array<ComPtr<ID3D11Texture2D>, 3> buffers_;
    std::array<ComPtr<ID3D11RenderTargetView>, 3> targets_;
    ComPtr<ID3D11DepthStencilView> depth_;
};
}
