#include "DirectRenderer.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace ashen::dx {
void Check(HRESULT result, const char* operation) {
    if (SUCCEEDED(result)) return;
    char message[160]{};
    std::snprintf(message, sizeof(message), "%s failed (0x%08lx)", operation, static_cast<unsigned long>(result));
    throw std::runtime_error(message);
}

void Renderer::Open(HWND window) {
    window_ = window;
    ComPtr<IDXGIFactory4> factory;
    Check(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)), "Create DXGI factory");
    ComPtr<IDXGIFactory6> modern;
    factory.As(&modern);
    for (UINT i = 0; ; ++i) {
        ComPtr<IDXGIAdapter1> candidate;
        HRESULT result = modern ? modern->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&candidate))
                                : factory->EnumAdapters1(i, &candidate);
        if (result == DXGI_ERROR_NOT_FOUND) break;
        Check(result, "Enumerate graphics adapters");
        DXGI_ADAPTER_DESC1 desc{};
        Check(candidate->GetDesc1(&desc), "Read adapter description");
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        if (SUCCEEDED(D3D12CreateDevice(candidate.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
            adapter = candidate;
            break;
        }
    }
    if (!device) throw std::runtime_error("No hardware adapter supports Direct3D 12");
    D3D12_COMMAND_QUEUE_DESC q{};
    q.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    Check(device->CreateCommandQueue(&q, IID_PPV_ARGS(&queue)), "Create graphics queue");
    IUnknown* queues[]{queue.Get()};
    Check(D3D11On12CreateDevice(device.Get(), D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, queues, 1, 0,
                                &raster, &context, nullptr), "Create Direct3D raster context");
    Check(raster.As(&bridge), "Query 11-on-12 interface");
    D3D11_FEATURE_DATA_D3D11_OPTIONS1 options{};
    if (SUCCEEDED(raster->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS1,&options,sizeof(options))) &&
        options.ClearViewAlsoSupportsDepthOnlyFormats)
        context.As(&depthRectContext);
    Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "Create frame fence");
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_) Check(HRESULT_FROM_WIN32(GetLastError()), "Create frame event");
    ComPtr<IDXGIFactory5> capabilities;
    BOOL allowTearing = FALSE;
    if (SUCCEEDED(factory.As(&capabilities))) {
        capabilities->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing));
    }
    tearing_ = allowTearing != FALSE;
    RECT rect{};
    if (!GetClientRect(window_, &rect)) Check(HRESULT_FROM_WIN32(GetLastError()), "Read window size");
    width_ = std::max(1L, rect.right);
    height_ = std::max(1L, rect.bottom);
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = static_cast<UINT>(buffers_.size());
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Flags = tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    ComPtr<IDXGISwapChain1> swap;
    Check(factory->CreateSwapChainForHwnd(queue.Get(), window_, &desc, nullptr, nullptr, &swap), "Create game swap chain");
    Check(factory->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER), "Configure swap chain");
    Check(swap.As(&swap_), "Query current back buffer");
    AllocateTargets();
    BeginFrame();
}

void Renderer::AllocateTargets() {
    for (UINT i = 0; i < buffers_.size(); ++i) {
        ComPtr<ID3D12Resource> resource;
        Check(swap_->GetBuffer(i, IID_PPV_ARGS(&resource)), "Get swap chain resource");
        D3D11_RESOURCE_FLAGS flags{};
        flags.BindFlags = D3D11_BIND_RENDER_TARGET;
        Check(bridge->CreateWrappedResource(resource.Get(), &flags, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                             D3D12_RESOURCE_STATE_PRESENT, IID_PPV_ARGS(&buffers_[i])), "Wrap back buffer");
        Check(raster->CreateRenderTargetView(buffers_[i].Get(), nullptr, &targets_[i]), "Create back buffer view");
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> texture;
    Check(raster->CreateTexture2D(&desc, nullptr, &texture), "Allocate window depth buffer");
    Check(raster->CreateDepthStencilView(texture.Get(), nullptr, &depth_), "Create window depth view");
}

void Renderer::ReleaseFrame() {
    if (!acquired_) return;
    context->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11Resource* resource = buffers_[index_].Get();
    bridge->ReleaseWrappedResources(&resource, 1);
    context->Flush();
    acquired_ = false;
}

void Renderer::WaitIdle() {
    context->Flush();
    Check(queue->Signal(fence_.Get(), ++sequence_), "Signal graphics fence");
    if (fence_->GetCompletedValue() < sequence_) {
        Check(fence_->SetEventOnCompletion(sequence_, event_), "Register graphics fence event");
        if (WaitForSingleObject(event_, 10000) != WAIT_OBJECT_0) throw std::runtime_error("Graphics queue timed out");
    }
    Check(device->GetDeviceRemovedReason(), "Graphics device status");
}

void Renderer::Resize(UINT width, UINT height) {
    ReleaseFrame();
    WaitIdle();
    for (auto& target : targets_) target.Reset();
    for (auto& buffer : buffers_) buffer.Reset();
    depth_.Reset();
    context->Flush();
    WaitIdle();
    Check(swap_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0),
          "Resize game swap chain");
    width_ = width;
    height_ = height;
    AllocateTargets();
}

void Renderer::BeginFrame() {
    RECT rect{};
    if (GetClientRect(window_, &rect) && rect.right > 0 && rect.bottom > 0 &&
        (static_cast<UINT>(rect.right) != width_ || static_cast<UINT>(rect.bottom) != height_)) {
        Resize(rect.right, rect.bottom);
    }
    if (acquired_) return;
    ResetBindings();
    index_ = swap_->GetCurrentBackBufferIndex();
    ID3D11Resource* resource = buffers_[index_].Get();
    bridge->AcquireWrappedResources(&resource, 1);
    acquired_ = true;
    auto* target = Color();
    context->OMSetRenderTargets(1, &target, depth_.Get());
}

void Renderer::Present(bool vsync) {
    ReleaseFrame();
    Check(swap_->Present(vsync ? 1 : 0, !vsync && tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0), "Present game frame");
    BeginFrame();
}

ID3D11RenderTargetView* Renderer::Color() const { return targets_[index_].Get(); }
ID3D11Texture2D* Renderer::BackBuffer() const { return buffers_[index_].Get(); }

Renderer::~Renderer() {
    if (context && event_) {
        ReleaseFrame();
        context->ClearState();
        try { WaitIdle(); } catch (const std::exception& e) { OutputDebugStringA(e.what()); }
    }
    if (event_) CloseHandle(event_);
}
}
