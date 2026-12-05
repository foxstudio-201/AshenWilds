#include "core/SurroundDevice.h"
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xaudio2.h>
#include <array>
#include <atomic>
#include <bit>

namespace {
class SpeakerStream final:public SurroundDevice,private IXAudio2VoiceCallback {
    static constexpr unsigned frames=512;
    struct Buffer {std::array<float,frames*8> pcm;};
    std::array<Buffer,3> buffers{};
    bool comOwner=false;
    HMODULE dll=nullptr;
    IXAudio2* engine=nullptr;
    IXAudio2MasteringVoice* master=nullptr;
    IXAudio2SourceVoice* voice=nullptr;
    void* context=nullptr;
    SpatialRender render=nullptr;
    DWORD mask=0;
    unsigned channels=0;
    std::atomic<bool> active=false;
    void queue(Buffer& b){
        render(context,b.pcm.data(),frames,mask);
        XAUDIO2_BUFFER packet{};
        packet.pAudioData=reinterpret_cast<const BYTE*>(b.pcm.data());
        packet.AudioBytes=frames*channels*sizeof(float);
        packet.pContext=&b;
        voice->SubmitSourceBuffer(&packet);
    }
    void STDMETHODCALLTYPE OnBufferEnd(void* b)override{if(active.load())queue(*static_cast<Buffer*>(b));}
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32)override{}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd()override{}
    void STDMETHODCALLTYPE OnStreamEnd()override{}
    void STDMETHODCALLTYPE OnBufferStart(void*)override{}
    void STDMETHODCALLTYPE OnLoopEnd(void*)override{}
    void STDMETHODCALLTYPE OnVoiceError(void*,HRESULT)override{active=false;}
public:
    bool start(void* owner,SpatialRender fn){
        comOwner=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        dll=LoadLibraryExW(L"xaudio2_9.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!dll)return false;
        using Create=HRESULT(WINAPI*)(IXAudio2**,UINT32,XAUDIO2_PROCESSOR);
        auto create=reinterpret_cast<Create>(GetProcAddress(dll,"XAudio2Create"));
        if(!create||FAILED(create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))||FAILED(engine->CreateMasteringVoice(&master)))return false;
        XAUDIO2_VOICE_DETAILS details{};master->GetVoiceDetails(&details);
        channels=details.InputChannels;
        if(channels<4||channels>8||FAILED(master->GetChannelMask(&mask))||unsigned(std::popcount(mask))!=channels)return false;
        WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;fmt.nChannels=WORD(channels);fmt.nSamplesPerSec=32000;
        fmt.wBitsPerSample=32;fmt.nBlockAlign=WORD(4*channels);fmt.nAvgBytesPerSec=32000*fmt.nBlockAlign;
        if(FAILED(engine->CreateSourceVoice(&voice,&fmt,0,1.f,this)))return false;
        float direct[64]{};
        for(unsigned i=0;i<channels;++i)direct[i*channels+i]=1;
        if(FAILED(voice->SetOutputMatrix(master,channels,channels,direct)))return false;
        context=owner;render=fn;active=true;
        for(auto& b:buffers)queue(b);
        return SUCCEEDED(voice->Start());
    }
    ~SpeakerStream()override{
        active=false;
        if(voice){voice->Stop();voice->DestroyVoice();}
        if(master)master->DestroyVoice();
        if(engine)engine->Release();
        if(dll)FreeLibrary(dll);
        if(comOwner)CoUninitialize();
    }
};
}
std::unique_ptr<SurroundDevice> SurroundDevice::Open(void* p,SpatialRender r){
    auto stream=std::make_unique<SpeakerStream>();
    if(stream->start(p,r))return stream;
    return {};
}
#else
std::unique_ptr<SurroundDevice> SurroundDevice::Open(void*,SpatialRender){return {};}
#endif
