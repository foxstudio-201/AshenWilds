#include "DirectRL.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

using namespace ashen::dx;
const char* rlGetPixelFormatName(unsigned fmt){
    constexpr const char* names[]{"UNKNOWN","GRAYSCALE","GRAY_ALPHA","R5G6B5","R8G8B8","R5G5B5A1","R4G4B4A4","R8G8B8A8","R32","R32G32B32",
        "R32G32B32A32","R16","R16G16B16","R16G16B16A16","DXT1_RGB","DXT1_RGBA","DXT3_RGBA","DXT5_RGBA"};
    return fmt<std::size(names)?names[fmt]:"UNKNOWN";
}
extern "C" int GetPixelDataSize(int,int,int);
extern "C" void* MemAlloc(unsigned);
namespace {
DXGI_FORMAT nativeFormat(int fmt){
    switch(fmt){
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:return DXGI_FORMAT_R8G8B8A8_UNORM;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32:return DXGI_FORMAT_R32_FLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32:return DXGI_FORMAT_R32G32B32_FLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32:return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R16:return DXGI_FORMAT_R16_FLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16:case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16:return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case RL_PIXELFORMAT_COMPRESSED_DXT1_RGB:case RL_PIXELFORMAT_COMPRESSED_DXT1_RGBA:return DXGI_FORMAT_BC1_UNORM;
        case RL_PIXELFORMAT_COMPRESSED_DXT3_RGBA:return DXGI_FORMAT_BC2_UNORM;
        case RL_PIXELFORMAT_COMPRESSED_DXT5_RGBA:return DXGI_FORMAT_BC3_UNORM;
        default:return DXGI_FORMAT_UNKNOWN;
    }
}
bool convert(int fmt){return (fmt>=1&&fmt<RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)||fmt==RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16;}
void rgbaPixels(std::vector<unsigned char>& out,const unsigned char* src,int n,int fmt){
    if(fmt==RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16){
        out.resize(size_t(n)*8);
        constexpr unsigned short one=0x3c00;
        for(int i=0;i<n;++i){std::memcpy(out.data()+8*i,src+6*i,6);std::memcpy(out.data()+8*i+6,&one,2);}
        return;
    }
    out.resize(size_t(n)*4);
    for(int i=0;i<n;++i){
        auto* d=out.data()+4*i;d[3]=255;
        if(fmt==1||fmt==2){d[0]=d[1]=d[2]=src[i*fmt];if(fmt==2)d[3]=src[i*2+1];}
        else if(fmt==4)std::memcpy(d,src+i*3,3);
        else{
            unsigned v=src[2*i]|(unsigned(src[2*i+1])<<8);
            if(fmt==3){d[0]=(v>>11)*255/31;d[1]=((v>>5)&63)*255/63;d[2]=(v&31)*255/31;}
            else if(fmt==5){d[0]=(v>>11)*255/31;d[1]=((v>>6)&31)*255/31;d[2]=((v>>1)&31)*255/31;d[3]=(v&1)*255;}
            else{d[0]=(v>>12)*17;d[1]=((v>>8)&15)*17;d[2]=((v>>4)&15)*17;d[3]=(v&15)*17;}
        }
    }
}
unsigned pitch(int w,int fmt){
    if(fmt==RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16)return w*8;
    if(fmt>=14&&fmt<=17)return ((w+3)/4)*(fmt<=15?8:16);
    return convert(fmt)?w*4:GetPixelDataSize(w,1,fmt);
}
ID3D11Texture2D* asTexture(Image& image,ComPtr<ID3D11Texture2D>& ref){
    Check(image.resource.As(&ref),"Query 2D texture");return ref.Get();
}
void* readback(ID3D11Texture2D* src,int w,int h,int rowBytes){
    auto& device=R().device;
    D3D11_TEXTURE2D_DESC desc{};src->GetDesc(&desc);
    desc.MipLevels=1;desc.BindFlags=desc.MiscFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> dst;
    Check(device.raster->CreateTexture2D(&desc,nullptr,&dst),"Create pixel readback");
    device.context->CopySubresourceRegion(dst.Get(),0,0,0,0,src,0,nullptr);
    D3D11_MAPPED_SUBRESOURCE map{};
    Check(device.context->Map(dst.Get(),0,D3D11_MAP_READ,0,&map),"Read texture pixels");
    auto* data=static_cast<unsigned char*>(MemAlloc(rowBytes*h));
    if(data){
        if(UINT(h)>desc.Height||UINT(rowBytes)>map.RowPitch)std::memset(data,0,size_t(h)*rowBytes);
        for(UINT y=0;y<std::min(UINT(h),desc.Height);++y)
            std::memcpy(data+size_t(y)*rowBytes,static_cast<const char*>(map.pData)+size_t(y)*map.RowPitch,std::min(UINT(rowBytes),map.RowPitch));
    }
    device.context->Unmap(dst.Get(),0);return data;
}
}
unsigned rlLoadTexture(const void* data,int w,int h,int fmt,int count){
    if(w<=0||h<=0||count<=0||nativeFormat(fmt)==DXGI_FORMAT_UNKNOWN)return 0;
    std::vector<std::vector<unsigned char>> converted(count);
    std::vector<D3D11_SUBRESOURCE_DATA> levels;
    auto* p=static_cast<const unsigned char*>(data);
    for(int i=0,mw=w,mh=h;data&&i<count;++i,mw=std::max(1,mw/2),mh=std::max(1,mh/2)){
        if(convert(fmt))rgbaPixels(converted[i],p,mw*mh,fmt);
        levels.push_back({convert(fmt)?converted[i].data():p,pitch(mw,fmt),0});
        p+=GetPixelDataSize(mw,mh,fmt);
    }
    return R().frame.images.Add2D(w,h,nativeFormat(fmt),levels,data==nullptr);
}
unsigned rlLoadTextureDepth(int w,int h,bool){return R().frame.images.AddDepth(w,h);}
unsigned rlLoadTextureCubemap(const void* data,int size,int fmt,int mipmaps){
    if(size<=0||mipmaps<=0||nativeFormat(fmt)==DXGI_FORMAT_UNKNOWN)return 0;
    D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=size;d.MipLevels=mipmaps;d.ArraySize=6;d.SampleDesc.Count=1;
    d.Format=nativeFormat(fmt);d.MiscFlags=D3D11_RESOURCE_MISC_TEXTURECUBE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::vector<D3D11_SUBRESOURCE_DATA> levels(6*mipmaps);
    std::vector<std::vector<unsigned char>> converted(levels.size());
    auto* source=static_cast<const unsigned char*>(data);
    for(int face=0;data&&face<6;++face)for(int mip=0,w=size;mip<mipmaps;++mip,w=std::max(1,w/2)){
        int i=face*mipmaps+mip;
        if(convert(fmt))rgbaPixels(converted[i],source,w*w,fmt);
        levels[i]={convert(fmt)?converted[i].data():source,pitch(w,fmt),0};
        source+=GetPixelDataSize(w,w,fmt);
    }
    ComPtr<ID3D11Texture2D> texture;
    Check(R().device.raster->CreateTexture2D(&d,data?levels.data():nullptr,&texture),"Create cube texture");
    return R().frame.images.Import(texture.Get());
}
void rlUnloadTexture(unsigned id){R().frame.images.Remove(id);}
void rlUpdateTexture(unsigned id,int x,int y,int w,int h,int fmt,const void* data){
    auto* im=R().frame.images.Get(id);if(!im)return;
    std::vector<unsigned char> converted;
    if(convert(fmt)){rgbaPixels(converted,static_cast<const unsigned char*>(data),w*h,fmt);data=converted.data();}
    D3D11_BOX box{UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
    R().device.context->UpdateSubresource(im->resource.Get(),0,&box,data,pitch(w,fmt),0);
}
void rlGenTextureMipmaps(unsigned id,int w,int h,int fmt,int* levels){
    auto& images=R().frame.images;auto* im=images.Get(id);if(!im||!levels)return;
    auto old=im->resource;
    auto generated=images.Add2D(w,h,nativeFormat(fmt),{},true,true);
    im=images.Get(id);auto* other=images.Get(generated);
    R().device.context->CopySubresourceRegion(other->resource.Get(),0,0,0,0,old.Get(),0,nullptr);
    R().device.context->GenerateMips(other->view.Get());
    std::swap(im->resource,other->resource);std::swap(im->view,other->view);std::swap(im->color,other->color);
    images.Remove(generated);*levels=std::bit_width(unsigned(std::max(w,h)));
}
void rlTextureParameters(unsigned id,int param,int value){
    auto& images=R().frame.images;auto* im=images.Get(id);if(!im)return;
    auto d=im->sampling;
    if(param==RL_TEXTURE_WRAP_S||param==RL_TEXTURE_WRAP_T){
        auto mode=value==RL_TEXTURE_WRAP_CLAMP?D3D11_TEXTURE_ADDRESS_CLAMP:value==RL_TEXTURE_WRAP_MIRROR_REPEAT?D3D11_TEXTURE_ADDRESS_MIRROR:value==RL_TEXTURE_WRAP_MIRROR_CLAMP?D3D11_TEXTURE_ADDRESS_MIRROR_ONCE:D3D11_TEXTURE_ADDRESS_WRAP;
        (param==RL_TEXTURE_WRAP_S?d.AddressU:d.AddressV)=mode;
    }else if(param==RL_TEXTURE_FILTER_ANISOTROPIC){
        d.MaxAnisotropy=std::clamp(value,1,16);if(value>1)d.Filter=D3D11_FILTER_ANISOTROPIC;
    }else if(param==RL_TEXTURE_MAG_FILTER||param==RL_TEXTURE_MIN_FILTER){
        bool linear=value==RL_TEXTURE_FILTER_LINEAR||value==RL_TEXTURE_FILTER_MIP_LINEAR||value==RL_TEXTURE_FILTER_LINEAR_MIP_NEAREST;
        int flags=int(d.Filter)&0x15;
        flags=param==RL_TEXTURE_MAG_FILTER?((flags&~4)|(linear?4:0)):((flags&4)|(linear?16:0)|((value==RL_TEXTURE_FILTER_MIP_LINEAR||value==RL_TEXTURE_FILTER_NEAREST_MIP_LINEAR)?1:0));
        d.Filter=static_cast<D3D11_FILTER>(flags);
        if(param==RL_TEXTURE_MIN_FILTER)d.MaxLOD=value==RL_TEXTURE_FILTER_NEAREST||value==RL_TEXTURE_FILTER_LINEAR?0:D3D11_FLOAT32_MAX;
    }else if(param==RL_TEXTURE_MIPMAP_BIAS_RATIO)d.MipLODBias=value/100.f;
    else return;
    images.SetSampling(id,d);
}
void rlCubemapParameters(unsigned id,int param,int value){rlTextureParameters(id,param,value);}
void* rlReadTexturePixels(unsigned id,int w,int h,int fmt){
    auto* im=R().frame.images.Get(id);if(!im)return nullptr;
    ComPtr<ID3D11Texture2D> tex;asTexture(*im,tex);
    if(fmt==RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16){
        auto* input=static_cast<unsigned char*>(readback(tex.Get(),w,h,w*8));
        if(input)for(int i=0;i<w*h;++i)std::memmove(input+6*i,input+8*i,6);
        return input;
    }
    if(convert(fmt)){
        auto* input=static_cast<unsigned char*>(readback(tex.Get(),w,h,w*4));
        if(!input)return nullptr;
        for(int i=0;i<w*h;++i){
            auto* pixel=input+4*i;
            if(fmt==1)input[i]=pixel[0];
            else if(fmt==2){input[2*i]=pixel[0];input[2*i+1]=pixel[3];}
            else if(fmt==4)std::memmove(input+3*i,pixel,3);
            else{
                unsigned r=pixel[0],g=pixel[1],b=pixel[2],a=pixel[3];
                unsigned short v=fmt==3?((r>>3)<<11)|((g>>2)<<5)|(b>>3):fmt==5?((r>>3)<<11)|((g>>3)<<6)|((b>>3)<<1)|(a>>7):((r>>4)<<12)|((g>>4)<<8)|((b>>4)<<4)|(a>>4);
                std::memcpy(input+2*i,&v,2);
            }
        }
        return input;
    }
    return readback(tex.Get(),w,h,pitch(w,fmt));
}
unsigned char* rlReadScreenPixels(int w,int h){return static_cast<unsigned char*>(readback(R().device.BackBuffer(),w,h,w*4));}
unsigned rlLoadFramebuffer(){auto& f=R().frame;auto id=f.next++;f.targets.emplace(id,Target{});return id;}
void rlEnableFramebuffer(unsigned id){R().frame.BindTargets(id,1);R().readTarget=id;}
void rlDisableFramebuffer(){rlEnableFramebuffer(0);}
unsigned rlGetActiveFramebuffer(){return R().frame.boundTarget;}
void rlActiveDrawBuffers(int n){R().frame.BindTargets(R().frame.boundTarget,n);}
void rlFramebufferAttach(unsigned id,unsigned texture,int type,int,int){
    auto& f=R().frame;auto& target=f.targets.at(id);
    if(type==RL_ATTACHMENT_DEPTH)target.depth=texture;
    else if(type>=0&&type<8)target.colors[type]=texture;
    if(f.boundTarget==id)f.BindTargets(id,f.drawBuffers);
}
bool rlFramebufferComplete(unsigned id){auto& t=R().frame.targets.at(id);return t.depth||t.colors[0];}
void rlUnloadFramebuffer(unsigned id){
    auto& f=R().frame;auto it=f.targets.find(id);if(it==f.targets.end())return;
    if(f.boundTarget==id)rlDisableFramebuffer();
    if(it->second.depth)f.images.Remove(it->second.depth);
    f.targets.erase(it);
}
void rlBindFramebuffer(unsigned target,unsigned id){
    if(target==RL_READ_FRAMEBUFFER)R().readTarget=id;
    else if(target==RL_DRAW_FRAMEBUFFER)R().frame.BindTargets(id,1);
    else rlEnableFramebuffer(id);
}
void rlBlitFramebuffer(int sx,int sy,int ex,int ey,int dx,int dy,int ax,int ay,int mask){
    auto& r=R();auto& f=r.frame;auto& dev=r.device;
    auto texture=[&](unsigned target,bool depth)->ID3D11Resource*{
        if(!target)return depth?nullptr:dev.BackBuffer();
        const auto& t=f.targets.at(target);
        auto* im=f.images.Get(depth?t.depth:t.colors[0]);
        return im?im->resource.Get():nullptr;
    };
    if(mask&0x0100){
        auto* src=texture(r.readTarget,true);auto* dst=texture(f.boundTarget,true);
        if(src&&dst&&src!=dst)dev.context->CopyResource(dst,src);
    }
    if(!(mask&0x4000))return;
    auto* src=texture(r.readTarget,false);auto* dst=texture(f.boundTarget,false);
    if(!src||!dst||src==dst)return;
    if(r.readTarget && f.boundTarget && ex-sx==ax-dx && ey-sy==ay-dy){
        D3D11_BOX rect{UINT(sx),UINT(sy),0,UINT(ex),UINT(ey),1};
        dev.context->CopySubresourceRegion(dst,0,dx,dy,0,src,0,&rect);return;
    }
    ComPtr<ID3D11Texture2D> source;
    Check(src->QueryInterface(IID_PPV_ARGS(&source)),"Get blit input");
    D3D11_TEXTURE2D_DESC extent{};source->GetDesc(&extent);
    unsigned image{};
    if(r.readTarget)image=f.targets.at(r.readTarget).colors[0];
    else{
        if(!r.screenCopy||extent.Width!=r.copyWidth||extent.Height!=r.copyHeight){
            f.images.Remove(r.screenCopy);
            r.screenCopy=f.images.Add2D(extent.Width,extent.Height,extent.Format,{},false);
            auto sampling=f.images.Get(r.screenCopy)->sampling;sampling.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            f.images.SetSampling(r.screenCopy,sampling);r.copyWidth=extent.Width;r.copyHeight=extent.Height;
        }
        dev.context->CopyResource(f.images.Get(r.screenCopy)->resource.Get(),src);image=r.screenCopy;
    }
    if(!r.blitProgram)r.blitProgram=f.NewMaterial("shaders/direct/blit.vs.cso","shaders/direct/blit.ps.cso");
    auto& blit=f.AtMaterial(r.blitProgram).pipeline;
    float u0=float(sx)/extent.Width,u1=float(ex)/extent.Width;
    float v0=float(sy)/extent.Height,v1=float(ey)/extent.Height;
    if(!r.readTarget){v0=1-v0;v1=1-v1;}
    if(!f.boundTarget)std::swap(v0,v1);
    float uv[]{u0,v0,u1-u0,v1-v0};
    blit.ps.Set("sourceRect",uv,sizeof(uv));
    UINT n=1;D3D11_VIEWPORT old{};dev.context->RSGetViewports(&n,&old);
    D3D11_VIEWPORT port{float(dx),float(f.boundTarget?dy:int(dev.Height())-ay),float(ax-dx),float(ay-dy),0,1};
    dev.context->RSSetViewports(1,&port);
    auto state=r.state;r.state.blend=r.state.depth=r.state.cull=r.state.scissor=false;r.state.mask=15;r.ApplyState();
    auto* im=f.images.Get(image);
    blit.ps.BindImage(dev.context.Get(),"sourceImage",im->view.Get(),im->sampler.Get());
    dev.context->IASetInputLayout(nullptr);dev.lastLayout=nullptr;
    blit.Draw(0,3,1,false,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    blit.ps.BindImage(dev.context.Get(),"sourceImage",nullptr,nullptr);
    dev.ClearTextureBindings();
    r.state=state;if(n){dev.context->RSSetViewports(1,&old);dev.lastViewport=old;}
}
