#include "core/SpatialAudio.h"
#include "raymath.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace {
SpatialAudio* stereoMixer=nullptr;
void stereoCallback(void* data,unsigned frames){stereoMixer->Mix(static_cast<float*>(data),frames,3);}
float sample(const std::vector<float>& data,float pos,bool loop){
    if(pos<0){if(!loop)return 0;pos+=float(data.size());}
    if(pos<0||pos>=float(data.size()))return 0;
    auto i=size_t(pos),next=i+1;
    if(next==data.size())next=loop?0:i;
    return std::lerp(data[i],data[next],pos-float(i));
}
float bearing(uint32_t bit){
    switch(bit){case 1:return -30;case 2:return 30;case 4:return 0;
        case 16:return -145;case 32:return 145;case 64:return -15;case 128:return 15;
        case 256:return 180;case 512:return -90;case 1024:return 90;default:return 0;}
}
}
bool SpatialAudio::Open(){
    speakers_=SurroundDevice::Open(this,[](void* p,float* out,unsigned n,uint32_t mask){static_cast<SpatialAudio*>(p)->Mix(out,n,mask);});
    if(speakers_){TraceLog(LOG_INFO,"AUDIO: discrete surround speaker output");return true;}
    stereo_=LoadAudioStream(32000,32,2);
    if(!IsAudioStreamValid(stereo_))return false;
    stereoMixer=this;SetAudioStreamCallback(stereo_,stereoCallback);
    PlayAudioStream(stereo_);return true;
}
void SpatialAudio::Close(){
    speakers_.reset();
    if(IsAudioStreamValid(stereo_)){StopAudioStream(stereo_);UnloadAudioStream(stereo_);stereo_={};stereoMixer=nullptr;}
    Silence();clips_.clear();
}
void SpatialAudio::Listen(Camera3D camera,float width,float ears,bool headphones,float volume){
    std::lock_guard guard(lock_);
    listener_=camera;width_=width;ears_=ears;headphones_=headphones;volume_=volume;
}
bool SpatialAudio::Emit(const std::string& path,Vector3 point,float range,float volume,float pitch,int loop,bool environment){
    // Decode on the game thread. Voices point at stable, immutable map entries.
    auto [it,added]=clips_.try_emplace(path);
    if(added){
        Wave wave=LoadWave(path.c_str());
        if(IsWaveValid(wave)){
            WaveFormat(&wave,32000,32,1);
            if(IsWaveValid(wave)&&wave.sampleSize==32&&wave.channels==1){
                auto* data=static_cast<float*>(wave.data);
                it->second.assign(data,data+wave.frameCount);
            }
            UnloadWave(wave);
        }
    }
    if(it->second.empty())return false;
    std::lock_guard guard(lock_);
    if(loop)for(auto& v:voices_)if(v.pcm&&v.loop==loop){v.point=point;v.gain=volume;return true;}
    auto free=std::find_if(voices_.begin(),voices_.end(),[](auto& v){return !v.pcm;});
    if(free==voices_.end())return true;
    *free={&it->second,point,0,pitch,range,volume,0,loop,environment};return true;
}
void SpatialAudio::SetEnvironmentLevel(float gain){std::lock_guard guard(lock_);environmentGain_=gain;}
void SpatialAudio::StopLoop(int id){std::lock_guard guard(lock_);for(auto& v:voices_)if(v.loop==id)v.gain=0;}
void SpatialAudio::Silence(){std::lock_guard guard(lock_);voices_={};}
void SpatialAudio::Mix(float* out,unsigned frames,uint32_t mask){
    std::lock_guard guard(lock_);
    const unsigned channels=std::popcount(mask);
    std::fill_n(out,frames*channels,0.f);
    Vector3 forward=Vector3Normalize(Vector3Subtract(listener_.target,listener_.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,listener_.up));
    for(auto& v:voices_)if(v.pcm){
        auto delta=Vector3Subtract(v.point,listener_.position);
        float distance=Vector3Length(delta);
        float side=Vector3DotProduct(delta,right)/std::max(.01f,distance);
        float front=Vector3DotProduct(delta,forward)/std::max(.01f,distance);
        float proximity=std::max(0.f,1-distance/v.range);
        float gain=v.gain*volume_*proximity*proximity*(v.environment?environmentGain_:1.f);
        float pan=std::clamp(side*width_,-1.f,1.f),rear=std::max(0.f,-front)*width_;
        bool binaural=headphones_&&ears_>0&&width_>0;
        const bool fronts=headphones_||channels==2||width_==0;
        if(fronts)gain*=1-.16f*rear;
        std::array<float,8> gains{};
        unsigned slot=0;float norm=0,angle=std::atan2(side,front);
        for(uint32_t bit=1;bit&&slot<channels;bit<<=1)if(mask&bit){
            float g=0;
            if(fronts)g=bit==1?std::sqrt(.5f*(1-pan)):bit==2?std::sqrt(.5f*(1+pan)):0;
            else if(bit!=8){
                float dot=std::cos(angle-bearing(bit)*DEG2RAD);
                float focus=std::pow(std::max(0.f,dot),4.f);
                g=std::lerp((bit==1||bit==2)?.7071f:0.f,focus,width_);
            }
            gains[slot++]=g;norm+=g*g;
        }
        float normalization=1/std::sqrt(std::max(.001f,norm));
        for(auto& g:gains)g*=normalization;
        // Head shadow and up to 0.64 ms interaural delay, in the camera's own left/right basis.
        const float delay=binaural?20.5f*ears_*pan:0;
        const float shadow=binaural?ears_*width_:0;
        float filterL=1-shadow*std::min(.91f,.65f*std::max(0.f,side)+.42f*rear);
        float filterR=1-shadow*std::min(.91f,.65f*std::max(0.f,-side)+.42f*rear);
        const auto& pcm=*v.pcm;
        for(unsigned i=0;i<frames;++i){
            const float position=v.cursor;
            float mono=sample(pcm,position,false);
            float l=mono,r=mono;
            if(binaural){
                if(delay>0)l=sample(pcm,position-delay*v.pitch,v.loop!=0);
                if(delay<0)r=sample(pcm,position+delay*v.pitch,v.loop!=0);
                v.low[0]+=filterL*(l-v.low[0]);v.low[1]+=filterR*(r-v.low[1]);
                l=v.low[0];r=v.low[1];
            }
            v.level+=(gain-v.level)*(v.loop?.0008f:.018f);
            for(unsigned ch=0;ch<channels;++ch)out[i*channels+ch]+=gains[ch]*v.level*(ch==0?l:ch==1?r:mono);
            v.cursor+=v.pitch;
            if(v.cursor>=float(pcm.size())){
                if(!v.loop){v.pcm=nullptr;break;}v.cursor-=float(pcm.size());
            }
        }
        if(v.loop&&v.gain==0&&v.level<.00005f)v.pcm=nullptr;
    }
    for(unsigned i=0;i<frames*channels;++i)out[i]=std::clamp(out[i],-1.f,1.f);
}
