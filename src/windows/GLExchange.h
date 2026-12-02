#pragma once
#include <d3d11_4.h>
// WGL owns the registered texture during GL drawing. Its D3D11 view signals
// completion on the D3D12 queue's fence before the compute passes read it.
struct GLExchange {
    using Open=HANDLE(WINAPI*)(void*);
    using Close=BOOL(WINAPI*)(HANDLE);
    using Register=HANDLE(WINAPI*)(HANDLE,void*,unsigned,unsigned,unsigned);
    using Unregister=BOOL(WINAPI*)(HANDLE,HANDLE);
    using Access=BOOL(WINAPI*)(HANDLE,int,HANDLE*);
    Open open=reinterpret_cast<Open>(wglGetProcAddress("wglDXOpenDeviceNV"));
    Close close=reinterpret_cast<Close>(wglGetProcAddress("wglDXCloseDeviceNV"));
    Register add=reinterpret_cast<Register>(wglGetProcAddress("wglDXRegisterObjectNV"));
    Unregister remove=reinterpret_cast<Unregister>(wglGetProcAddress("wglDXUnregisterObjectNV"));
    Access lock=reinterpret_cast<Access>(wglGetProcAddress("wglDXLockObjectsNV"));
    Access unlock=reinterpret_cast<Access>(wglGetProcAddress("wglDXUnlockObjectsNV"));
    Microsoft::WRL::ComPtr<ID3D11Device5> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext4> context;
    Microsoft::WRL::ComPtr<ID3D11Fence> fence;
    HANDLE handle=nullptr;
    bool locked=false;
    ~GLExchange(){if(handle)close(handle);}
    bool initialize(IDXGIAdapter1* adapter,ID3D12Device* native,ID3D12Fence* shared){
        if(!open||!close||!add||!remove||!lock||!unlock)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> base;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
        if(FAILED(D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&base,nullptr,&ctx))||
           FAILED(base.As(&device))||FAILED(ctx.As(&context)))return false;
        HANDLE h=nullptr;
        if(FAILED(native->CreateSharedHandle(shared,nullptr,GENERIC_ALL,nullptr,&h)))return false;
        auto hr=device->OpenSharedFence(h,IID_PPV_ARGS(&fence));CloseHandle(h);
        if(FAILED(hr))return false;
        handle=open(base.Get());return handle!=nullptr;
    }
};
