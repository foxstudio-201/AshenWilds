#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class HardwareFX {
public:
    struct Targets { unsigned color=0,depth=0,motion=0,output=0; };
    HardwareFX();
    ~HardwareFX();
    void Initialize();
    void Shutdown();
    bool Dlss() const;
    bool Rays() const;
    std::string AdapterName() const;
    int MaxViewChunks() const;
    bool VideoMemory(uint64_t& used,uint64_t& budget) const;
    std::array<int,2> Resolution(int preset,int width,int height);
    Targets Prepare(int w,int h,int ow,int oh,int preset,bool rays);
    bool NeedsGeometry(uint64_t revision) const;
    void Geometry(uint64_t revision,const std::vector<float>& xyz);
    unsigned Execute(const float* inverseVP,const float* sunlight,float jitterX,float jitterY,float dt,bool reset);
private:
    struct Device;
    std::unique_ptr<Device> device_;
};
