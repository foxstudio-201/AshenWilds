#include "render/CapePrint.h"
#include "core/ImageFile.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iomanip>

namespace {
Image Decode(const std::filesystem::path& path) {
    int w=0,h=0;std::vector<uint8_t> rgba;
    if(DecodeSystemImage(path,w,h,rgba)) {
        Image view{rgba.data(),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        return ImageCopy(view);
    }
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in || in.tellg()<=0 || in.tellg()>INT32_MAX) return {};
    std::vector<unsigned char> bytes(static_cast<size_t>(in.tellg()));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),bytes.size())) return {};
    std::string ext=path.extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    auto im=LoadImageFromMemory(ext.c_str(),bytes.data(),static_cast<int>(bytes.size()));
    if(im.data && im.format>=PIXELFORMAT_COMPRESSED_DXT1_RGB) {
        // Decode GPU-native block compression before reading or resizing pixels on the CPU.
        auto texture=LoadTextureFromImage(im);
        float q=std::min(1.f,1024.f/std::max(im.width,im.height));
        int outW=std::max(1,int(im.width*q)),outH=std::max(1,int(im.height*q));
        auto target=LoadRenderTexture(outW,outH);
        UnloadImage(im);im={};
        if(IsTextureValid(texture) && IsRenderTextureValid(target)) {
            BeginTextureMode(target);ClearBackground(BLANK);rlDisableColorBlend();
            DrawTexturePro(texture,{0,0,float(texture.width),float(texture.height)},{0,0,float(outW),float(outH)}, {},0,WHITE);
            rlDrawRenderBatchActive();rlEnableColorBlend();EndTextureMode();
            im=LoadImageFromTexture(target.texture);ImageFlipVertical(&im);
        }
        if(target.id) UnloadRenderTexture(target);
        if(texture.id) UnloadTexture(texture);
    }
    if(im.data) {
        if(std::max(im.width,im.height)>1024) {
            float q=1024.f/std::max(im.width,im.height);ImageResize(&im,std::max(1,int(im.width*q)),std::max(1,int(im.height*q)));
        }
        ImageFormat(&im,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    }
    return im;
}
}
bool CapePrint::Import(const std::filesystem::path& file,CapeLayer& result,std::string& error) {
    auto image=Decode(file);
    if(!IsImageValid(image)) {error="Could not read this image.";return false;}
    uint64_t hash=14695981039346656037ULL;
    auto mix=[&](uint8_t v){hash=(hash^v)*1099511628211ULL;};
    for(auto v:{image.width,image.height}) {mix(v&255);mix((v>>8)&255);}
    const auto* data=static_cast<const uint8_t*>(image.data);
    for(int i=0;i<image.width*image.height*4;++i) mix(data[i]);
    std::ostringstream id;id<<std::hex<<std::setfill('0')<<std::setw(16)<<hash<<".png";
    std::error_code ec;std::filesystem::create_directories(directory_,ec);
    const auto dest=directory_/id.str();
    if(!ec && !std::filesystem::is_regular_file(dest,ec)) {
        ec.clear(); int bytes=0;auto* png=ExportImageToMemory(image,".png",&bytes);
        auto temp=dest;temp+=".tmp";
        std::ofstream out(temp,std::ios::binary);
        if(png && bytes>0) out.write(reinterpret_cast<char*>(png),bytes);else out.setstate(std::ios::failbit);
        out.close();MemFree(png);
        if(out) std::filesystem::rename(temp,dest,ec);else ec=std::make_error_code(std::errc::io_error);
    }
    if(ec) {UnloadImage(image);error="Could not store the image in this profile.";return false;}
    auto& cached=images_[id.str()];
    if(cached.data) UnloadImage(image);else cached=image;
    auto name=file.stem().u8string();
    result.asset=id.str();result.name.assign(name.begin(),name.end());
    std::replace(result.name.begin(),result.name.end(),'\n',' ');
    return true;
}
void CapePrint::Compose(const Appearance& look) {
    const int style=look[Part::Cape].style;Color color=look.ColorFor(Part::Cape);
    if(last_==look.layers && lastStyle_==style && ColorIsEqual(color,lastColor_)) return;
    last_=look.layers;lastStyle_=style;lastColor_=color;
    const int w=256,h=style==1?272:480;
    Image canvas=GenImageColor(w,h,color);auto* dst=static_cast<Color*>(canvas.data);
    for(const auto& layer:look.layers) {
        auto it=images_.find(layer.asset);
        if(it==images_.end()) {
            auto im=Decode(directory_/layer.asset);it=images_.emplace(layer.asset,im).first;
            if(!im.data) TraceLog(LOG_WARNING,"CAPE: missing print %s",layer.asset.c_str());
        }
        const auto& im=it->second;if(!im.data) continue;
        const auto* src=static_cast<const Color*>(im.data);
        float lx=layer.x*w,ly=layer.y*h,sw=layer.width*w,sh=sw*im.height/im.width;
        float co=std::cos(layer.angle*DEG2RAD),si=std::sin(layer.angle*DEG2RAD);
        float rx=.5f*(std::abs(co)*sw+std::abs(si)*sh),ry=.5f*(std::abs(si)*sw+std::abs(co)*sh);
        for(int y=std::max(0,int(std::floor(ly-ry)));y<std::min(h,int(std::ceil(ly+ry)));++y)
            for(int x=std::max(0,int(std::floor(lx-rx)));x<std::min(w,int(std::ceil(lx+rx)));++x) {
                float dx=x+.5f-lx,dy=y+.5f-ly;
                float u=(dx*co+dy*si)/sw+.5f,v=(-dx*si+dy*co)/sh+.5f;
                if(u<0||u>=1||v<0||v>=1) continue;
                auto c=src[std::min(im.height-1,int(v*im.height))*im.width+std::min(im.width-1,int(u*im.width))];
                c.a=static_cast<unsigned char>(c.a*layer.opacity+.5f);
                if(c.a) dst[y*w+x]=ColorAlphaBlend(dst[y*w+x],c,WHITE);
            }
    }
    if(composite_.id && composite_.height!=h) {UnloadTexture(composite_);composite_={};}
    if(!composite_.id) composite_=LoadTextureFromImage(canvas);else UpdateTexture(composite_,canvas.data);
    UnloadImage(canvas);
}
void CapePrint::Release() {
    for(auto& [key,im]:images_) if(im.data) UnloadImage(im);
    if(composite_.id) UnloadTexture(composite_);
}
