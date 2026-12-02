#include "render/HardwareFX.h"
#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include "windows/GLExchange.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#ifdef ASHEN_NGX
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_d3d.h>
#endif
#ifdef ASHEN_DXR
#include "contact_dxr.h"
#endif
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr,const char* op){
    if(FAILED(hr)){std::printf("GPU: %s failed 0x%08lx\n",op,(unsigned long)hr);throw std::runtime_error(op);}
}
void glCheck(const char* op){if(auto error=glGetError()){std::printf("GPU: %s GL error %x\n",op,error);throw std::runtime_error(op);}}
template<class T>T proc(const char* name){
    auto p=wglGetProcAddress(name);if(!p)throw std::runtime_error(name);return reinterpret_cast<T>(p);
}
struct Texture {
    ComPtr<ID3D12Resource> res,upload,download;
    ComPtr<ID3D11Texture2D> view,glView;
    HANDLE registration=nullptr;
    void *uploadPtr=nullptr,*downloadPtr=nullptr;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    unsigned gl=0,format=0,type=0;int stride=0;
};
D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE type){D3D12_HEAP_PROPERTIES h{};h.Type=type;h.CreationNodeMask=h.VisibleNodeMask=1;return h;}
void transition(ID3D12GraphicsCommandList* cmd,ID3D12Resource* r,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};cmd->ResourceBarrier(1,&b);
}
#ifdef ASHEN_NGX
auto quality(int mode){return mode==1?NVSDK_NGX_PerfQuality_Value_MaxQuality:mode==2?NVSDK_NGX_PerfQuality_Value_Balanced:NVSDK_NGX_PerfQuality_Value_MaxPerf;}
#endif
}
struct HardwareFX::Device {
    GLExchange exchange;
    ComPtr<IDXGIAdapter3> memoryAdapter;
    bool direct=false;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Device5> rt;
    ComPtr<ID3D12GraphicsCommandList4> raysCmd;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> descriptors;
    ComPtr<ID3D12Resource> blas,tlas;
    HANDLE event=nullptr;uint64_t serial=0,revision=0;
    std::array<Texture,4> images;
    std::array<int,5> config{};
    std::array<int,3> optimalKey{};
    std::array<int,2> optimalSize{};
    bool dlss=false,rays=false,activeRays=false,first=true;
#ifdef ASHEN_NGX
    bool ngx=false;
    NVSDK_NGX_Parameter* params=nullptr;
    NVSDK_NGX_Handle* feature=nullptr;
#endif
    void open(){
        check(allocator->Reset(),"allocator reset");check(cmd->Reset(allocator.Get(),nullptr),"command list reset");
    }
    void submit(){
        check(cmd->Close(),"close");ID3D12CommandList* list=cmd.Get();queue->ExecuteCommandLists(1,&list);
        check(queue->Signal(fence.Get(),++serial),"signal");
        if(fence->GetCompletedValue()<serial){
            check(fence->SetEventOnCompletion(serial,event),"register fence");
            if(WaitForSingleObject(event,10000)!=WAIT_OBJECT_0)throw std::runtime_error("GPU fence timeout");
        }
        check(device->GetDeviceRemovedReason(),"device status");
    }
    void create(){
        while(glGetError()){}
        LUID luid{};auto get=proc<void(APIENTRY*)(unsigned,unsigned char*)>("glGetUnsignedBytevEXT");
        get(0x9599,reinterpret_cast<unsigned char*>(&luid));glCheck("GL adapter LUID");
        ComPtr<IDXGIFactory4> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI");
        ComPtr<IDXGIAdapter1> adapter;check(factory->EnumAdapterByLuid(luid,IID_PPV_ARGS(&adapter)),"match OpenGL adapter");
        adapter.As(&memoryAdapter);
        check(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"D3D12 device");
        D3D12_COMMAND_QUEUE_DESC q{};check(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"queue");
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)),"allocator");
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&cmd)),"list");
        check(cmd->Close(),"initialize list");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&fence)),"shared fence");
        direct=exchange.initialize(adapter.Get(),device.Get(),fence.Get());
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event)throw std::runtime_error("GPU event");
#ifdef ASHEN_DXR
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 caps{};
        if(SUCCEEDED(device.As(&rt))&&SUCCEEDED(cmd.As(&raysCmd))&&SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&caps,sizeof(caps)))&&caps.RaytracingTier>=D3D12_RAYTRACING_TIER_1_1){
            try{createPipeline();rays=true;}catch(const std::exception& e){std::printf("DXR: %s\n",e.what());}
        }
#endif
#ifdef ASHEN_NGX
        wchar_t dir[MAX_PATH]{};GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
        std::filesystem::path cache=std::filesystem::path(dir)/"AshenWilds"/"NGX";std::error_code ec;std::filesystem::create_directories(cache,ec);
        auto result=NVSDK_NGX_D3D12_Init_with_ProjectID("11fe976c-eebf-427e-9693-f68902843fa1",NVSDK_NGX_ENGINE_TYPE_CUSTOM,ASHEN_VERSION,cache.c_str(),device.Get());
        ngx=NVSDK_NGX_SUCCEED(result);
        if(ngx && NVSDK_NGX_SUCCEED(NVSDK_NGX_D3D12_GetCapabilityParameters(&params))){
            int available=0;params->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available);dlss=available!=0;
        }
        std::printf("NGX: init %08x\n",unsigned(result));
#endif
        std::printf("GPU: OpenGL / D3D12 adapter ready, DLSS %d, DXR %d\n",dlss,rays);
    }
    void ownership(bool toGL){
        HANDLE handles[4]{};int count=0;
        for(auto& t:images)if(t.registration)handles[count++]=t.registration;
        if(!count||toGL==exchange.locked)return;
        if(!(toGL?exchange.lock:exchange.unlock)(exchange.handle,count,handles))throw std::runtime_error("WGL texture ownership");
        exchange.locked=toGL;

    }
    void releaseImages(){
        glFinish();if(exchange.locked){try{ownership(false);}catch(const std::exception&){exchange.locked=false;}}
        for(auto& t:images)if(t.registration)exchange.remove(exchange.handle,t.registration);
#ifdef ASHEN_NGX
        if(feature){NVSDK_NGX_D3D12_ReleaseFeature(feature);feature=nullptr;}
#endif
        for(auto& t:images){if(t.gl)glDeleteTextures(1,&t.gl);if(t.uploadPtr)t.upload->Unmap(0,nullptr);if(t.downloadPtr)t.download->Unmap(0,nullptr);t={};}
        config={};first=true;
    }
    ~Device(){
        releaseImages();
#ifdef ASHEN_NGX
        if(params)NVSDK_NGX_D3D12_DestroyParameters(params);
        if(ngx)NVSDK_NGX_D3D12_Shutdown1(device.Get());
#endif
        if(event)CloseHandle(event);
    }
    void texture(Texture& t,int w,int h,DXGI_FORMAT fmt,unsigned internal,bool input,bool output){
        D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=w;desc.Height=h;desc.DepthOrArraySize=desc.MipLevels=1;
        desc.Format=fmt;desc.SampleDesc.Count=1;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if(direct){
            D3D11_TEXTURE2D_DESC native{};native.Width=w;native.Height=h;native.MipLevels=native.ArraySize=native.SampleDesc.Count=1;
            native.Format=fmt;native.Usage=D3D11_USAGE_DEFAULT;
            native.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
            native.MiscFlags=D3D11_RESOURCE_MISC_SHARED_NTHANDLE|D3D11_RESOURCE_MISC_SHARED;
            check(exchange.device->CreateTexture2D(&native,nullptr,&t.view),"shareable D3D11 texture");
            ComPtr<IDXGIResource1> shared;check(t.view.As(&shared),"texture sharing");
            HANDLE handle{};check(shared->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&handle),"export D3D11 texture");
            auto hr=device->OpenSharedHandle(handle,IID_PPV_ARGS(&t.res));CloseHandle(handle);check(hr,"D3D12 view");
            native.MiscFlags=0;native.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            check(exchange.device->CreateTexture2D(&native,nullptr,&t.glView),"WGL texture");
            glGenTextures(1,&t.gl);t.registration=exchange.add(exchange.handle,t.glView.Get(),t.gl,GL_TEXTURE_2D,1);
            if(!t.registration)throw std::runtime_error("WGL register");
            return;
        }
        auto props=heap(D3D12_HEAP_TYPE_DEFAULT);
        check(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&t.res)),"native texture");
        uint64_t bytes;device->GetCopyableFootprints(&desc,0,1,0,&t.footprint,nullptr,nullptr,&bytes);
        D3D12_RESOURCE_DESC pack{};pack.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;pack.Width=uint64_t(t.footprint.Footprint.RowPitch)*h;
        pack.Height=pack.DepthOrArraySize=pack.MipLevels=1;pack.SampleDesc.Count=1;pack.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        auto staging=[&](D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state,ComPtr<ID3D12Resource>& res,void** ptr){
            auto hprops=heap(type);check(device->CreateCommittedResource(&hprops,D3D12_HEAP_FLAG_NONE,&pack,state,nullptr,IID_PPV_ARGS(&res)),"staging buffer");
            check(res->Map(0,nullptr,ptr),"map staging buffer");
        };
        if(input)staging(D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,t.upload,&t.uploadPtr);
        if(output)staging(D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,t.download,&t.downloadPtr);
        t.format=fmt==DXGI_FORMAT_R32_FLOAT?0x1903:fmt==DXGI_FORMAT_R16G16_FLOAT?0x8227:GL_RGBA;
        t.type=fmt==DXGI_FORMAT_R32_FLOAT?GL_FLOAT:0x140B;
        t.stride=t.footprint.Footprint.RowPitch/(t.format==GL_RGBA?8:4);
        glGenTextures(1,&t.gl);glBindTexture(GL_TEXTURE_2D,t.gl);glTexImage2D(GL_TEXTURE_2D,0,internal,w,h,0,t.format,t.type,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);glBindTexture(GL_TEXTURE_2D,0);glCheck("allocate OpenGL texture");
    }
    void resize(const std::array<int,5>& shape){
        releaseImages();auto [w,h,ow,oh,mode]=shape;while(glGetError()){}
        texture(images[0],w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,0x881A,true,true);texture(images[1],w,h,DXGI_FORMAT_R32_FLOAT,0x822E,true,false);
        texture(images[2],w,h,DXGI_FORMAT_R16G16_FLOAT,0x822F,mode!=0,false);
        if(mode){
            texture(images[3],ow,oh,DXGI_FORMAT_R16G16B16A16_FLOAT,0x881A,false,true);
#ifdef ASHEN_NGX
            NVSDK_NGX_DLSS_Create_Params p{};p.Feature.InWidth=w;p.Feature.InHeight=h;p.Feature.InTargetWidth=ow;p.Feature.InTargetHeight=oh;p.Feature.InPerfQualityValue=quality(mode);
            p.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            open();auto result=NGX_D3D12_CREATE_DLSS_EXT(cmd.Get(),1,1,&feature,params,&p);submit();
            if(NVSDK_NGX_FAILED(result)){dlss=false;throw std::runtime_error("DLSS creation");}
#endif
        }
        if(direct){ownership(true);
            for(const auto& t:images)if(t.gl){
                glBindTexture(GL_TEXTURE_2D,t.gl);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            }glBindTexture(GL_TEXTURE_2D,0);glCheck("WGL configure");
        }
        if(rays){
            D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Texture2D.MipLevels=1;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            auto handle=descriptors->GetCPUDescriptorHandleForHeapStart();device->CreateShaderResourceView(images[1].res.Get(),&srv,handle);handle.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};uav.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;uav.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;device->CreateUnorderedAccessView(images[0].res.Get(),nullptr,&uav,handle);
        }
        config=shape;
    }
    void createPipeline();
    void geometry(const std::vector<float>& xyz);
    ComPtr<ID3D12Resource> buffer(uint64_t size,D3D12_RESOURCE_STATES state,bool upload=false,const void* bytes=nullptr){
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=size;d.Height=d.DepthOrArraySize=d.MipLevels=1;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d.Flags=upload?D3D12_RESOURCE_FLAG_NONE:D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        auto props=heap(upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> resource;check(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&resource)),"geometry buffer");
        if(bytes){void* ptr=nullptr;D3D12_RANGE none{};check(resource->Map(0,&none,&ptr),"map geometry");std::memcpy(ptr,bytes,size);resource->Unmap(0,nullptr);}
        return resource;
    }
    unsigned run(const float* inv,const float* sun,float jx,float jy,float dt,bool reset){
        auto [w,h,ow,oh,mode]=config;
        if(direct){
            ownership(false);
            for(int i=0;i<(mode?3:2);++i)exchange.context->CopyResource(images[i].view.Get(),images[i].glView.Get());
            check(exchange.context->Signal(exchange.fence.Get(),++serial),"GL handoff");exchange.context->Flush();check(queue->Wait(fence.Get(),serial),"D3D12 handoff");
        }else for(int i=0;i<(mode?3:2);++i){auto& t=images[i];glPixelStorei(GL_PACK_ROW_LENGTH,t.stride);
            glBindTexture(GL_TEXTURE_2D,t.gl);glGetTexImage(GL_TEXTURE_2D,0,t.format,t.type,t.uploadPtr);}
        glPixelStorei(GL_PACK_ROW_LENGTH,0);glBindTexture(GL_TEXTURE_2D,0);glCheck("GL transfer");open();
        constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,write=D3D12_RESOURCE_STATE_UNORDERED_ACCESS,common=D3D12_RESOURCE_STATE_COMMON;
        auto transfer=[&](Texture& t,bool upload){
            D3D12_TEXTURE_COPY_LOCATION pix{};pix.pResource=t.res.Get();pix.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION pack{};pack.pResource=upload?t.upload.Get():t.download.Get();pack.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;pack.PlacedFootprint=t.footprint;
            auto src=upload?pack:pix,dst=upload?pix:pack;
            auto needed=upload?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_COPY_SOURCE;transition(cmd.Get(),t.res.Get(),common,needed);
            cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            transition(cmd.Get(),t.res.Get(),needed,common);
        };
        if(!direct)for(int i=0;i<(mode?3:2);++i)transfer(images[i],true);
        transition(cmd.Get(),images[1].res.Get(),common,read);
        bool trace=activeRays && tlas;
        if(trace){
            transition(cmd.Get(),images[0].res.Get(),common,write);cmd->SetComputeRootSignature(root.Get());cmd->SetPipelineState(pipeline.Get());
            ID3D12DescriptorHeap* heaps[]={descriptors.Get()};cmd->SetDescriptorHeaps(1,heaps);cmd->SetComputeRootShaderResourceView(0,tlas->GetGPUVirtualAddress());
            cmd->SetComputeRootDescriptorTable(1,descriptors->GetGPUDescriptorHandleForHeapStart());
            cmd->SetComputeRoot32BitConstants(2,16,inv,0);cmd->SetComputeRoot32BitConstants(2,3,sun,16);cmd->SetComputeRoot32BitConstant(2,w,19);cmd->SetComputeRoot32BitConstant(2,h,20);
            cmd->Dispatch((w+7)/8,(h+7)/8,1);transition(cmd.Get(),images[0].res.Get(),write,common);
        }
        bool evaluated=false;
#ifdef ASHEN_NGX
        if(mode&&feature){
            transition(cmd.Get(),images[0].res.Get(),common,read);transition(cmd.Get(),images[2].res.Get(),common,read);transition(cmd.Get(),images[3].res.Get(),common,write);
            NVSDK_NGX_D3D12_DLSS_Eval_Params p{};p.Feature.pInColor=images[0].res.Get();p.Feature.pInOutput=images[3].res.Get();p.pInDepth=images[1].res.Get();p.pInMotionVectors=images[2].res.Get();
            p.InRenderSubrectDimensions={unsigned(w),unsigned(h)};p.InJitterOffsetX=-jx;p.InJitterOffsetY=-jy;p.InMVScaleX=p.InMVScaleY=p.InPreExposure=p.InExposureScale=1.f;
            p.InReset=first||reset;p.InFrameTimeDeltaInMsec=dt*1000;
            auto result=NGX_D3D12_EVALUATE_DLSS_EXT(cmd.Get(),feature,params,&p);evaluated=NVSDK_NGX_SUCCEED(result);
            if(!evaluated){std::printf("NGX: evaluation failed %x\n",unsigned(result));dlss=false;}
            transition(cmd.Get(),images[3].res.Get(),write,common);transition(cmd.Get(),images[2].res.Get(),read,common);transition(cmd.Get(),images[0].res.Get(),read,common);
        }
#endif
        transition(cmd.Get(),images[1].res.Get(),read,common);
        auto& output=images[evaluated?3:0];if(!direct)transfer(output,false);submit();
        if(direct){exchange.context->CopyResource(output.glView.Get(),output.view.Get());exchange.context->Flush();ownership(true);}else {
        glPixelStorei(GL_UNPACK_ROW_LENGTH,output.stride);glBindTexture(GL_TEXTURE_2D,output.gl);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,evaluated?ow:w,evaluated?oh:h,output.format,output.type,output.downloadPtr);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glBindTexture(GL_TEXTURE_2D,0);glCheck("GL acquire");}
        if(first||reset)std::printf("GPU: frame %dx%d -> %dx%d, NGX evaluated=%d, DXR dispatched=%d\n",w,h,ow,oh,evaluated,trace);
        first=false;return evaluated?images[3].gl:images[0].gl;
    }
};
void HardwareFX::Device::createPipeline(){
#ifdef ASHEN_DXR
    D3D12_DESCRIPTOR_RANGE ranges[2]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,1,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,0,0,1}};
    D3D12_ROOT_PARAMETER args[3]{};args[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;args[0].Descriptor.ShaderRegister=0;
    args[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;args[1].DescriptorTable={2,ranges};
    args[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;args[2].Constants={0,0,21};
    D3D12_ROOT_SIGNATURE_DESC rs{3,args,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};ComPtr<ID3DBlob> blob,err;
    check(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err),"serialize DXR signature");
    check(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"DXR signature");
    D3D12_COMPUTE_PIPELINE_STATE_DESC p{};p.pRootSignature=root.Get();p.CS={contactDXIL,sizeof(contactDXIL)};
    check(device->CreateComputePipelineState(&p,IID_PPV_ARGS(&pipeline)),"DXR pipeline");
    D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,2,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
    check(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&descriptors)),"DXR descriptors");
#endif
}
void HardwareFX::Device::geometry(const std::vector<float>& xyz){
    blas.Reset();tlas.Reset();if(xyz.size()<9)return;
    auto verts=buffer(xyz.size()*sizeof(float),D3D12_RESOURCE_STATE_GENERIC_READ,true,xyz.data());
    D3D12_RAYTRACING_GEOMETRY_DESC geo{};geo.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;geo.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    geo.Triangles.VertexBuffer={verts->GetGPUVirtualAddress(),12};geo.Triangles.VertexCount=UINT(xyz.size()/3);geo.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
    auto build=[&](D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in,ComPtr<ID3D12Resource>& result){
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes{};rt->GetRaytracingAccelerationStructurePrebuildInfo(&in,&sizes);
        auto scratch=buffer(sizes.ScratchDataSizeInBytes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        result=buffer(sizes.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC desc{};desc.Inputs=in;desc.DestAccelerationStructureData=result->GetGPUVirtualAddress();desc.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
        open();raysCmd->BuildRaytracingAccelerationStructure(&desc,0,nullptr);D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;b.UAV.pResource=result.Get();cmd->ResourceBarrier(1,&b);submit();
    };
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    in.DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;in.NumDescs=1;in.pGeometryDescs=&geo;build(in,blas);
    D3D12_RAYTRACING_INSTANCE_DESC instance{};instance.Transform[0][0]=instance.Transform[1][1]=instance.Transform[2][2]=1;instance.InstanceMask=255;instance.AccelerationStructure=blas->GetGPUVirtualAddress();
    auto instances=buffer(sizeof(instance),D3D12_RESOURCE_STATE_GENERIC_READ,true,&instance);
    in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;in.InstanceDescs=instances->GetGPUVirtualAddress();build(in,tlas);
    std::printf("DXR: built %zu scene triangles\n",xyz.size()/9);
}
HardwareFX::HardwareFX()=default;HardwareFX::~HardwareFX()=default;
void HardwareFX::Initialize(){try{device_=std::make_unique<Device>();device_->create();}catch(const std::exception& e){std::printf("GPU: native effects unavailable (%s)\n",e.what());device_.reset();}}
void HardwareFX::Shutdown(){device_.reset();}
bool HardwareFX::Dlss() const{return device_&&device_->dlss;}
bool HardwareFX::Rays() const{return device_&&device_->rays;}
bool HardwareFX::VideoMemory(uint64_t& used,uint64_t& budget) const{
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if(!device_||!device_->memoryAdapter||FAILED(device_->memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)))return false;
    used=info.CurrentUsage;budget=info.Budget;
    return true;
}
std::array<int,2> HardwareFX::Resolution(int mode,int w,int h){
#ifdef ASHEN_NGX
    if(mode&&Dlss()){
        std::array key{mode,w,h};
        if(device_->optimalKey==key)return device_->optimalSize;
        unsigned x,y,mx,my,nx,ny;float sharp;
        if(NVSDK_NGX_SUCCEED(NGX_DLSS_GET_OPTIMAL_SETTINGS(device_->params,w,h,quality(mode),&x,&y,&mx,&my,&nx,&ny,&sharp))&&x&&y){
            device_->optimalKey=key;return device_->optimalSize={int(x),int(y)};
        }
        device_->dlss=false;
    }
#endif
    return {w,h};
}
HardwareFX::Targets HardwareFX::Prepare(int w,int h,int ow,int oh,int mode,bool rays){
    mode=Dlss()?mode:0;rays&=Rays();
    if(!mode&&!rays){if(device_&&device_->config[0])device_->releaseImages();return {};}
    try{
        device_->activeRays=rays;
        const std::array shape{w,h,ow,oh,mode};
        if(shape!=device_->config){
            try{device_->resize(shape);}
            catch(const std::exception& error){if(!device_->direct)throw;std::printf("GPU: direct interop unavailable (%s, %lu)\n",error.what(),GetLastError());device_->releaseImages();device_->direct=false;device_->resize(shape);}
            std::printf("GPU: transfer via %s\n",device_->direct?"shared GPU textures":"staging");
        }
        auto& t=device_->images;return {t[0].gl,t[1].gl,t[2].gl,t[3].gl};
    }catch(const std::exception& e){std::printf("GPU: framebuffer setup failed (%s)\n",e.what());if(mode&&!device_->dlss){device_->releaseImages();}else device_.reset();return {};}
}
bool HardwareFX::NeedsGeometry(uint64_t rev) const{return Rays()&&device_->revision!=rev;}
void HardwareFX::Geometry(uint64_t rev,const std::vector<float>& xyz){try{device_->geometry(xyz);device_->revision=rev;}catch(const std::exception& e){std::printf("DXR: %s\n",e.what());device_->rays=false;}}
unsigned HardwareFX::Execute(const float* inv,const float* sun,float x,float y,float dt,bool reset){try{return device_->run(inv,sun,x,y,dt,reset);}catch(const std::exception& e){std::printf("GPU: dispatch failed (%s)\n",e.what());device_.reset();return 0;}}
#else
struct HardwareFX::Device {};
HardwareFX::HardwareFX()=default;HardwareFX::~HardwareFX()=default;void HardwareFX::Initialize(){}void HardwareFX::Shutdown(){}
bool HardwareFX::Dlss()const{return false;}bool HardwareFX::Rays()const{return false;}
bool HardwareFX::VideoMemory(uint64_t&,uint64_t&) const{return false;}
std::array<int,2> HardwareFX::Resolution(int,int w,int h){return {w,h};}
HardwareFX::Targets HardwareFX::Prepare(int,int,int,int,int,bool){return {};}
bool HardwareFX::NeedsGeometry(uint64_t)const{return false;}void HardwareFX::Geometry(uint64_t,const std::vector<float>&){}
unsigned HardwareFX::Execute(const float*,const float*,float,float,float,bool){return 0;}
#endif
