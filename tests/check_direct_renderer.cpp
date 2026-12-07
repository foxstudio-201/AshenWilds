#include "DirectFrame.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>

using namespace ashen::dx;

namespace {
struct Window {
    HWND handle = CreateWindowExW(0, L"STATIC", L"Ashen Wilds graphics verification", WS_POPUP, 0, 0, 128, 96,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ~Window() { if (handle) DestroyWindow(handle); }
};
struct Vertex { float x, y, z, u, v; unsigned color; };

void VerifyShadowAtlas(Renderer& gpu) {
    if(!gpu.depthRectContext)return; // The fallback redraws all rows.
    Frame frame(gpu);
    const unsigned depth=frame.images.AddDepth(12,8);
    frame.targets[1].depth=depth;
    frame.BindTargets(1,0);
    const auto* image=frame.images.Get(depth);
    gpu.context->ClearDepthStencilView(image->depth.Get(),D3D11_CLEAR_DEPTH,.25f,0);
    frame.ClearDepthRegion({0,2,12,4});
    frame.BindTargets(0,1);
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=12;desc.Height=8;desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    Check(gpu.raster->CreateTexture2D(&desc,nullptr,&copy),"Create atlas readback");
    gpu.context->CopyResource(copy.Get(),image->resource.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Check(gpu.context->Map(copy.Get(),0,D3D11_MAP_READ,0,&mapped),"Read shadow rows");
    bool correct=true;
    for(UINT y=0;y<desc.Height;++y){
        auto row=reinterpret_cast<const float*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch);
        for(UINT x=0;x<desc.Width;++x)correct&=row[x]==(y>=2&&y<4?1.f:.25f);
    }
    gpu.context->Unmap(copy.Get(),0);
    if(!correct)throw std::runtime_error("Updating a light changed another shadow atlas row");
    std::puts("PASS: clearing torch shadows preserves neighboring atlas rows");
}

void VerifyRainFilm(Renderer& gpu,const std::filesystem::path& shaders) {
    // Measure the film's coverage independently of the changing reflection and ripples.
    Frame frame(gpu);
    constexpr UINT width=96,height=64;
    const auto color=frame.images.Add2D(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,{},true,false);
    const auto depth=frame.images.AddDepth(width,height);
    frame.targets[1].colors[0]=color;frame.targets[1].depth=depth;
    frame.BindTargets(1,1);
    D3D11_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    gpu.context->RSSetViewports(1,&viewport);
    const auto program=frame.NewMaterial(shaders/"river.vs.cso",shaders/"river.ps.cso");
    auto uniform=[&](const char* name,const auto& v){frame.Constant(program,frame.Location(program,name),&v,sizeof(v));};
    const float eye[]{8,-58,-5270},fog[]{1,0,0},resolution[]{float(width),float(height)};
    float projection[]{.24f,0,0,0, 0,.6f,0,0, 0,.09f,0,0, -1.92f,36.f+5272.f*.09f-.42f,.4f,1};
    uniform("mvp",projection);uniform("viewVP",projection);uniform("eye",eye);uniform("resolution",resolution);
    uniform("puddleRadius",17.f);uniform("puddleReflection",1);uniform("puddleSharpness",1.f);
    uniform("film",1);uniform("daylight",1.f);uniform("fogNear",-2.f);uniform("fogFar",-1.f);uniform("fogColor",fog);
    struct RainVertex{float x,y,z,u,v,nx,ny,nz;unsigned color;};
    std::vector<RainVertex> vertices;
    for(int z=0;z<10;++z)for(int x=4;x<12;++x)for(int i:{0,1,2,0,2,3}){
        float u=float(i>=2),v=float(i==1||i==2);
        vertices.push_back({x+u,-59.992f,z-5272.f+v,u,v,0,1,0,0xff000000u});
    }
    auto buffer=frame.NewBuffer(vertices.data(),UINT(vertices.size()*sizeof(RainVertex)),false);
    VertexArray mesh;
    mesh.attributes[0]={buffer,sizeof(RainVertex),0,0,DXGI_FORMAT_R32G32B32_FLOAT,true};
    mesh.attributes[1]={buffer,sizeof(RainVertex),12,0,DXGI_FORMAT_R32G32_FLOAT,true};
    mesh.attributes[2]={buffer,sizeof(RainVertex),20,0,DXGI_FORMAT_R32G32B32_FLOAT,true};
    mesh.attributes[3]={buffer,sizeof(RainVertex),32,0,DXGI_FORMAT_R8G8B8A8_UNORM,true};
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> state;
    Check(gpu.raster->CreateRasterizerState(&raster,&state),"Create rain test rasterizer");
    gpu.context->RSSetState(state.Get());
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width;desc.Height=height;desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    Check(gpu.raster->CreateTexture2D(&desc,nullptr,&copy),"Create film readback");
    constexpr float black[]{0,0,0,1};
    auto coverage=[&](float time){
        uniform("time",time);
        frame.Draw(program,mesh,0,UINT(vertices.size()),1,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        gpu.context->CopyResource(copy.Get(),frame.images.Get(color)->resource.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check(gpu.context->Map(copy.Get(),0,D3D11_MAP_READ,0,&mapped),"Read rain film coverage");
        std::vector<unsigned char> mask;
        for(UINT y=0;y<height;++y){
            auto row=static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch;
            for(UINT x=0;x<width;++x)mask.push_back(row[4*x]);
        }
        gpu.context->Unmap(copy.Get(),0);
        return mask;
    };
    auto originalCoverage=[&](float time){
        frame.Clear(black);
        gpu.context->ClearDepthStencilView(frame.images.Get(depth)->depth.Get(),D3D11_CLEAR_DEPTH,.7f,0);
        return coverage(time);
    };
    const auto first=originalCoverage(0);
    const auto wet=std::count_if(first.begin(),first.end(),[](auto value){return value>64;});
    if(wet<100||first!=originalCoverage(1)||first!=originalCoverage(15))throw std::runtime_error("Unstable rain film coverage at grazing incidence");
    uniform("puddleReflection",0);uniform("puddleSharpness",0.f);
    if(originalCoverage(0)!=first)throw std::runtime_error("Reflection settings changed the rain film footprint");
    uniform("puddleRadius",0.f);
    auto dry=originalCoverage(0);
    if(std::any_of(dry.begin(),dry.end(),[](auto value){return value>64;}))throw std::runtime_error("Disabled puddles still cover terrain");
    uniform("puddleRadius",17.f);uniform("puddleReflection",1);uniform("puddleSharpness",1.f);
    // Render a large terrain face below the finer film quads, then compare with
    // the same film drawn against empty depth at each individual camera position.
    // Fog colors isolate the layer while retaining both production vertex shaders.
    using namespace DirectX;
    for(auto& v:vertices){v.x-=3866.f;v.y-=1.f;v.z+=4885.f;}
    frame.UpdateBuffer(buffer,0,vertices.data(),UINT(vertices.size()*sizeof(RainVertex)));
    const auto ground=frame.NewMaterial(shaders/"terrain.vs.cso",shaders/"terrain.ps.cso");
    const float corners[][3]={{-3900,-61,-440},{-3900,-61,-340},{-3800,-61,-340},
                             {-3900,-61,-440},{-3800,-61,-340},{-3800,-61,-440}};
    VertexArray floor;
    floor.attributes[0]={frame.NewBuffer(corners,sizeof(corners),false),12,0,0,DXGI_FORMAT_R32G32B32_FLOAT,true};
    auto setGround=[&](const char* name,const auto& v){frame.Constant(ground,frame.Location(ground,name),&v,sizeof(v));};
    XMFLOAT4X4 identity,perspective;
    XMStoreFloat4x4(&identity,XMMatrixIdentity());
    const auto lens=XMMatrixSet(1.f,0,0,0, 0,1.5f,0,0, 0,0,-1.000020f,-1, 0,0,-.0200002f,0);
    XMStoreFloat4x4(&perspective,lens);
    const float groundColor[]{0,0,0};
    setGround("matModel",identity);setGround("clipBelow",-10000.f);setGround("fogColor",groundColor);
    setGround("matProjection",perspective);uniform("matProjection",perspective);
    size_t tested=0,missing=0;
    for(int i=0;i<16;++i){
        const float camera[]{-3851.5f+i*.006f,-59.43f,-387.5f};
        auto view=XMMatrixLookToRH(XMVectorSet(camera[0],camera[1],camera[2],1),
            XMVectorSet(-.88f,-.17f,.43f,0),XMVectorSet(0,1,0,0));
        XMFLOAT4X4 vp;XMStoreFloat4x4(&vp,view*lens);
        setGround("mvp",vp);uniform("mvp",vp);uniform("eye",camera);
        frame.Clear(black);const auto free=coverage(float(i));
        frame.Clear(black);frame.Draw(ground,floor,0,6,1,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const auto supported=coverage(float(i));
        for(size_t k=0;k<free.size();++k)if(free[k]>64){++tested;if(supported[k]<free[k]/2)++missing;}
        if(i==0){
            XMFLOAT4X4 occluder;XMStoreFloat4x4(&occluder,XMMatrixTranslation(0,.25f,0)*view*lens);
            setGround("mvp",occluder);
            frame.Clear(black);frame.Draw(ground,floor,0,6,1,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            const auto hidden=coverage(0);
            if(std::any_of(hidden.begin(),hidden.end(),[](auto value){return value>64;}))
                throw std::runtime_error("Rain film shows through foreground terrain");
        }
    }
    std::printf("Rain film over actual terrain depth: %zu/%zu missing samples\n",missing,tested);
    if(tested<500||missing>tested/1000)throw std::runtime_error("Terrain intermittently occludes the rain layer");
    gpu.context->RSSetState(nullptr);frame.BindTargets(0,1);
    std::printf("PASS: rain film stays on %zu wet pixels as water animation advances\n",size_t(wet));
}

void VerifyLunarLighting(Renderer& gpu,const std::filesystem::path& shaders){
    Frame frame(gpu);
    constexpr UINT size=64;
    const auto color=frame.images.Add2D(size,size,DXGI_FORMAT_R8G8B8A8_UNORM,{},true,false);
    frame.targets[1].colors[0]=color;frame.BindTargets(1,1);
    D3D11_VIEWPORT viewport{0,0,float(size),float(size),0,1};
    gpu.context->RSSetViewports(1,&viewport);
    const auto program=frame.NewMaterial(shaders/"sky.vs.cso",shaders/"sky.ps.cso");
    auto uniform=[&](const char* name,const auto& v){frame.Constant(program,frame.Location(program,name),&v,sizeof(v));};
    const float mvp[]{10,0,0,0, 0,0,0,0, 0,10,0,0, 0,0,.5f,1};
    const float eye[]{0,3100,0},orbital[]{1,1};
    const float moons[][4]={{0,30000,0,1475},{0,-46000,0,760}};
    const unsigned white=~0u;
    const D3D11_SUBRESOURCE_DATA texels[]={{&white,4,0}};
    const auto image=frame.images.Add2D(1,1,DXGI_FORMAT_R8G8B8A8_UNORM,texels,false,false);
    uniform("moonSurface",0);
    frame.units[0]=image;
    uniform("mvp",mvp);uniform("orbitalView",orbital);uniform("mirrorEye",eye);
    frame.Constant(program,frame.Location(program,"moonBodies"),moons,16,2);
    const float vertices[][3]={{-.1f,1,-.1f},{.1f,1,-.1f},{.1f,1,.1f},{-.1f,1,-.1f},{.1f,1,.1f},{-.1f,1,.1f}};
    auto buffer=frame.NewBuffer(vertices,sizeof(vertices),false);VertexArray mesh;
    mesh.attributes[0]={buffer,12,0,0,DXGI_FORMAT_R32G32B32_FLOAT,true};
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> state;
    Check(gpu.raster->CreateRasterizerState(&raster,&state),"Create moon rasterizer");gpu.context->RSSetState(state.Get());
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=size;desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    Check(gpu.raster->CreateTexture2D(&desc,nullptr,&copy),"Create lunar readback");
    auto halves=[&](float primaryX,float primaryY,float companionX){
        const float stars[][4]={{primaryX,primaryY,0,220000},{companionX,0,0,138000}};
        frame.Constant(program,frame.Location(program,"stellarBodies"),stars,16,2);
        constexpr float black[]{0,0,0,1};frame.Clear(black);
        frame.Draw(program,mesh,0,6,1,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        gpu.context->CopyResource(copy.Get(),frame.images.Get(color)->resource.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};Check(gpu.context->Map(copy.Get(),0,D3D11_MAP_READ,0,&mapped),"Read moon terminator");
        const auto* row=static_cast<const unsigned char*>(mapped.pData)+(size/2)*mapped.RowPitch;
        std::array<int,2> value{row[4*20],row[4*44]};gpu.context->Unmap(copy.Get(),0);return value;
    };
    auto right=halves(7200000,30000,-7000000),left=halves(-7200000,30000,7000000);
    auto eclipse=halves(0,-7200000,7000000);
    if(right[1]<=right[0]+20||left[0]<=left[1]+20||std::max(eclipse[0],eclipse[1])>12 ||
       right!=halves(7200000,30000,7000000))throw std::runtime_error("Incorrect lunar illumination from the binary stars or planet shadow");
    gpu.context->RSSetState(nullptr);frame.BindTargets(0,1);
    std::puts("PASS: rendered lunar terminator follows the primary alone and darkens in the planetary shadow");
}

void VerifyDraw(Renderer& gpu, const std::filesystem::path& shaders) {
    ShaderStage vs, ps;
    vs.Load(gpu.raster.Get(), shaders / "default.vs.cso", true);
    ps.Load(gpu.raster.Get(), shaders / "default.ps.cso", false);
    if (!vs.HasConstant("mvp") || !ps.HasConstant("colDiffuse") || !ps.HasTexture("texture0"))
        throw std::runtime_error("Missing material bindings");
    const D3D11_INPUT_ELEMENT_DESC attrs[] = {
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 3, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    auto layout = vs.Layout(gpu.raster.Get(), attrs);
    auto* ctx = gpu.context.Get();
    ctx->IASetInputLayout(layout.Get());
    constexpr Vertex vertices[] = {{-.7f,.8f,0,0,0,~0u},{.7f,.8f,0,0,0,~0u},{0,-.8f,0,0,0,~0u}};
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(vertices);
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA data{vertices};
    ComPtr<ID3D11Buffer> buffer;
    Check(gpu.raster->CreateBuffer(&desc, &data, &buffer), "Create test vertices");
    UINT stride = sizeof(Vertex), offset = 0;
    ctx->IASetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D11_TEXTURE2D_DESC td{};
    td.Width = td.Height = td.ArraySize = td.MipLevels = td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    unsigned pixel = 0xff4422cc;
    D3D11_SUBRESOURCE_DATA texels{&pixel, 4};
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    Check(gpu.raster->CreateTexture2D(&td, &texels, &tex), "Create test texture");
    Check(gpu.raster->CreateShaderResourceView(tex.Get(), nullptr, &srv), "Create test texture view");
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    Check(gpu.raster->CreateSamplerState(&sd, &sampler), "Create test sampler");
    const float mvp[]{1,0,0,0, 0,1,0,0, 0,0,1,0, .2f,0,0,1};
    const float white[]{1,1,1,1}, black[]{0,0,0,1};
    vs.Set("mvp", mvp, sizeof(mvp));
    ps.Set("colDiffuse", white, sizeof(white));
    vs.Bind(ctx);
    ps.Bind(ctx);
    ps.BindImage(ctx, "texture0", srv.Get(), sampler.Get());
    D3D11_VIEWPORT viewport{0, 0, float(gpu.Width()), float(gpu.Height()), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->ClearRenderTargetView(gpu.Color(), black);
    ctx->ClearDepthStencilView(gpu.Depth(), D3D11_CLEAR_DEPTH, 1, 0);
    ctx->Draw(3, 0);
    D3D11_TEXTURE2D_DESC read{};
    gpu.BackBuffer()->GetDesc(&read);
    read.BindFlags = read.MiscFlags = 0;
    read.Usage = D3D11_USAGE_STAGING;
    read.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> capture;
    Check(gpu.raster->CreateTexture2D(&read, nullptr, &capture), "Create readback");
    ctx->CopyResource(capture.Get(), gpu.BackBuffer());
    D3D11_MAPPED_SUBRESOURCE map{};
    Check(ctx->Map(capture.Get(), 0, D3D11_MAP_READ, 0, &map), "Read rendered frame");
    auto sample = [&](UINT x, UINT y) {
        return reinterpret_cast<const unsigned*>(static_cast<const char*>(map.pData) + y * map.RowPitch)[x];
    };
    bool correct = sample(read.Width / 2, read.Height / 2) == pixel && sample(1, 1) == 0xff000000 &&
                   sample(read.Width / 2, read.Height * 4 / 5) == 0xff000000;
    ctx->Unmap(capture.Get(), 0);
    if (!correct) throw std::runtime_error("Rendered pixels differ from the transformed, textured triangle");
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        Window window;
        if (!window.handle) throw std::runtime_error("Cannot open test window");
        Renderer gpu;
        gpu.Open(window.handle);
        VerifyShadowAtlas(gpu);
        VerifyRainFilm(gpu,argv[1]);
        VerifyLunarLighting(gpu,argv[1]);
        unsigned count = 0;
        for (const auto& file : std::filesystem::directory_iterator(argv[1])) {
            if (file.path().extension() != ".cso") continue;
            ShaderStage stage;
            stage.Load(gpu.raster.Get(), file.path(), file.path().stem().extension() == ".vs");
            ++count;
        }
        VerifyDraw(gpu, argv[1]);
        gpu.Present(false);
        SetWindowPos(window.handle, nullptr, 0, 0, 180, 114, SWP_NOMOVE | SWP_NOZORDER);
        gpu.BeginFrame();
        if (gpu.Width() != 180 || gpu.Height() != 114) throw std::runtime_error("Swap chain did not resize");
        VerifyDraw(gpu, argv[1]);
        gpu.Present(true);
        gpu.WaitIdle();
        if (GetModuleHandleW(L"opengl32.dll") || GetModuleHandleW(L"libEGL.dll") || GetModuleHandleW(L"libGLESv2.dll"))
            throw std::runtime_error("OpenGL or EGL was loaded by the Windows renderer");
        DXGI_ADAPTER_DESC1 adapter{};
        Check(gpu.adapter->GetDesc1(&adapter), "Read test adapter");
        std::printf("%u shader stages validated on %ls; draw, readback, resize and present passed\n", count, adapter.Description);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    return 0;
}
