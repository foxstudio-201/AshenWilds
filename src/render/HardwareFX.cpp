#include "render/HardwareFX.h"
#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "windows/DirectRL.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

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
struct Texture {
    ComPtr<ID3D12Resource> res;
    ComPtr<ID3D11Texture2D> view;
    unsigned id=0;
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
    bool rasterOwns=false;
    std::string adapterName="Unknown GPU";
    uint64_t dedicatedMemory=0;
    ComPtr<IDXGIAdapter3> memoryAdapter;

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
        auto& raster=ashen::dx::R().device;
        device=raster.device;
        queue=raster.queue;
        raster.adapter.As(&memoryAdapter);
        DXGI_ADAPTER_DESC desc{};
        if(SUCCEEDED(raster.adapter->GetDesc(&desc))){
            char name[256]{};
            WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,name,int(sizeof(name)),nullptr,nullptr);
            adapterName=name;
            dedicatedMemory=desc.DedicatedVideoMemory;
        }
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)),"allocator");
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&cmd)),"list");
        check(cmd->Close(),"initialize list");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&fence)),"shared fence");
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
        std::printf("GPU: Direct3D 12 adapter ready, DLSS %d, DXR %d\n",dlss,rays);
    }
    void ownership(bool rasterOwnsNext){
        if(rasterOwnsNext==rasterOwns)return;
        auto& gpu=ashen::dx::R().device;
        ID3D11Resource* views[4]{};
        unsigned count=0;
        for(auto& image:images)if(image.view)views[count++]=image.view.Get();
        if(count){
            if(rasterOwnsNext)gpu.bridge->AcquireWrappedResources(views,count);
            else{gpu.bridge->ReleaseWrappedResources(views,count);gpu.context->Flush();}
        }
        rasterOwns=rasterOwnsNext;
    }
    void releaseImages(){
        ownership(false);
#ifdef ASHEN_NGX
        if(feature){NVSDK_NGX_D3D12_ReleaseFeature(feature);feature=nullptr;}
#endif
        for(auto& image:images){if(image.id)ashen::dx::R().frame.images.Remove(image.id);image={};}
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
    void texture(Texture& image,int w,int h,DXGI_FORMAT fmt){
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=w;desc.Height=h;
        desc.DepthOrArraySize=desc.MipLevels=1;desc.Format=fmt;desc.SampleDesc.Count=1;
        desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        auto props=heap(D3D12_HEAP_TYPE_DEFAULT);
        check(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COMMON,nullptr,
              IID_PPV_ARGS(&image.res)),"Allocate effects target");
        D3D11_RESOURCE_FLAGS flags{};
        flags.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        auto& raster=ashen::dx::R();
        check(raster.device.bridge->CreateWrappedResource(image.res.Get(),&flags,D3D12_RESOURCE_STATE_RENDER_TARGET,
              D3D12_RESOURCE_STATE_COMMON,IID_PPV_ARGS(&image.view)),"Share effects target on graphics queue");
        image.id=raster.frame.images.Import(image.view.Get());
        auto d=raster.frame.images.Get(image.id)->sampling;
        d.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;d.AddressU=d.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP;
        raster.frame.images.SetSampling(image.id,d);
    }
    void resize(const std::array<int,5>& shape){
        releaseImages();auto [w,h,ow,oh,mode]=shape;
        texture(images[0],w,h,DXGI_FORMAT_R16G16B16A16_FLOAT);texture(images[1],w,h,DXGI_FORMAT_R32_FLOAT);
        texture(images[2],w,h,DXGI_FORMAT_R16G16_FLOAT);
        if(mode){
            texture(images[3],ow,oh,DXGI_FORMAT_R16G16B16A16_FLOAT);
#ifdef ASHEN_NGX
            NVSDK_NGX_DLSS_Create_Params p{};p.Feature.InWidth=w;p.Feature.InHeight=h;p.Feature.InTargetWidth=ow;p.Feature.InTargetHeight=oh;p.Feature.InPerfQualityValue=quality(mode);
            p.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            open();auto result=NGX_D3D12_CREATE_DLSS_EXT(cmd.Get(),1,1,&feature,params,&p);submit();
            if(NVSDK_NGX_FAILED(result)){dlss=false;throw std::runtime_error("DLSS creation");}
#endif
        }
        ownership(true);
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
        ownership(false);
        open();
        constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,write=D3D12_RESOURCE_STATE_UNORDERED_ACCESS,common=D3D12_RESOURCE_STATE_COMMON;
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
        submit();
        ownership(true);
        if(first||reset)std::printf("GPU: frame %dx%d -> %dx%d, NGX evaluated=%d, DXR dispatched=%d\n",w,h,ow,oh,evaluated,trace);
        first=false;return evaluated?images[3].id:images[0].id;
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
std::string HardwareFX::AdapterName() const{return device_?device_->adapterName:"Unknown GPU";}
int HardwareFX::MaxViewChunks() const{
    const uint64_t gib=uint64_t(1)<<30;
    if(device_&&device_->dedicatedMemory>=20*gib)return 4096;
    if(device_&&device_->dedicatedMemory>=12*gib)return 2048;
    return 1024;
}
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
            device_->resize(shape);
        }
        auto& t=device_->images;return {t[0].id,t[1].id,t[2].id,t[3].id};
    }catch(const std::exception& e){std::printf("GPU: framebuffer setup failed (%s)\n",e.what());if(mode&&!device_->dlss){device_->releaseImages();}else device_.reset();return {};}
}
bool HardwareFX::NeedsGeometry(uint64_t rev) const{return Rays()&&device_->revision!=rev;}
void HardwareFX::Geometry(uint64_t rev,const std::vector<float>& xyz){try{device_->geometry(xyz);device_->revision=rev;}catch(const std::exception& e){std::printf("DXR: %s\n",e.what());device_->rays=false;}}
unsigned HardwareFX::Execute(const float* inv,const float* sun,float x,float y,float dt,bool reset){try{return device_->run(inv,sun,x,y,dt,reset);}catch(const std::exception& e){std::printf("GPU: dispatch failed (%s)\n",e.what());device_.reset();return 0;}}
#else
struct HardwareFX::Device {};
HardwareFX::HardwareFX()=default;HardwareFX::~HardwareFX()=default;void HardwareFX::Initialize(){}void HardwareFX::Shutdown(){}
bool HardwareFX::Dlss()const{return false;}bool HardwareFX::Rays()const{return false;}
std::string HardwareFX::AdapterName()const{return "OpenGL";}
int HardwareFX::MaxViewChunks()const{return 1024;}
bool HardwareFX::VideoMemory(uint64_t&,uint64_t&) const{return false;}
std::array<int,2> HardwareFX::Resolution(int,int w,int h){return {w,h};}
HardwareFX::Targets HardwareFX::Prepare(int,int,int,int,int,bool){return {};}
bool HardwareFX::NeedsGeometry(uint64_t)const{return false;}void HardwareFX::Geometry(uint64_t,const std::vector<float>&){}
unsigned HardwareFX::Execute(const float*,const float*,float,float,float,bool){return 0;}
#endif
