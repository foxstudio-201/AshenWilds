#include "core/ImageFile.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cmath>
#include <algorithm>
using Microsoft::WRL::ComPtr;
std::vector<std::filesystem::path> ChooseImages(void* window) {
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW box{};
    box.lStructSize=sizeof(box);box.hwndOwner=static_cast<HWND>(window);
    box.lpstrFile=buffer.data();box.nMaxFile=static_cast<DWORD>(buffer.size());
    box.lpstrFilter=L"Image files\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.gif;*.webp;*.ico;*.tga;*.dds;*.qoi;*.psd;*.hdr\0All files\0*.*\0";
    box.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&box)) return {};
    std::filesystem::path first(buffer.data());auto next=buffer.data()+wcslen(buffer.data())+1;
    if(!*next) return {first};
    std::vector<std::filesystem::path> result;
    for(;*next;next+=wcslen(next)+1) result.push_back(first/next);
    return result;
}
bool DecodeSystemImage(const std::filesystem::path& path,int& width,int& height,std::vector<std::uint8_t>& rgba) {
    const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    struct End {bool owned;~End(){if(owned) CoUninitialize();}} end{SUCCEEDED(init)};
    ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame))) return false;
    UINT w,h;if(FAILED(frame->GetSize(&w,&h))||!w||!h) return false;
    ComPtr<IWICBitmapSource> source;frame.As(&source);
    if(std::max(w,h)>1024) {
        double q=1024./std::max(w,h);w=std::max(1u,static_cast<UINT>(std::round(w*q)));h=std::max(1u,static_cast<UINT>(std::round(h*q)));
        ComPtr<IWICBitmapScaler> scaler;
        if(FAILED(factory->CreateBitmapScaler(&scaler))||FAILED(scaler->Initialize(source.Get(),w,h,WICBitmapInterpolationModeFant))) return false;
        scaler.As(&source);
    }
    ComPtr<IWICFormatConverter> converter;
    if(FAILED(factory->CreateFormatConverter(&converter)) || FAILED(converter->Initialize(source.Get(),GUID_WICPixelFormat32bppRGBA,
       WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    rgba.resize(w*h*4);width=w;height=h;
    return SUCCEEDED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(rgba.size()),rgba.data()));
}
#else
std::vector<std::filesystem::path> ChooseImages(void*) {return {};}
bool DecodeSystemImage(const std::filesystem::path&,int&,int&,std::vector<std::uint8_t>&){return false;}
#endif
