#pragma once
#include "core/SurroundDevice.h"
#include "raylib.h"
#include <array>
#include <map>
#include <mutex>
#include <string>
#include <vector>

class SpatialAudio {
public:
    bool Open();
    void Close();
    void Listen(Camera3D camera,float width,float ears,bool headphones,float volume);
    bool Emit(const std::string& path,Vector3 point,float range,float volume,float pitch,int loop=0,bool environment=false);
    void SetEnvironmentLevel(float gain);
    void StopLoop(int id);
    void Silence();
    // Also used by the multichannel device and the offline channel checks.
    void Mix(float* output,unsigned frames,uint32_t mask);
private:
    struct Voice {
        const std::vector<float>* pcm=nullptr;
        Vector3 point{};
        float cursor=0,pitch=1,range=1,gain=0,level=0;
        int loop=0;
        bool environment=false;
        std::array<float,2> low{};
    };
    std::array<Voice,36> voices_{};
    std::map<std::string,std::vector<float>> clips_;
    Camera3D listener_{{},{0,0,-1},{0,1,0},60,0};
    std::mutex lock_;
    float width_=1,ears_=1,volume_=1,environmentGain_=1;
    bool headphones_=true;
    AudioStream stereo_{};
    std::unique_ptr<SurroundDevice> speakers_;
};
