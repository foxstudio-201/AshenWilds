#pragma once
#include <cstdint>
#include <vector>

class HardwareFX;
struct PerformanceStats {
    void Sample(double now,double updateMs,const HardwareFX& hardware);
    void Reset();
    void BeginGpu();
    void EndGpu();
    void ReleaseGpu();
    double gpuMs=-1;
    double fps=0,frameMs=0,p95=0,update=0,cpuPercent=-1;
    uint64_t ram=0,vram=0,budget=0;
    bool hasVram=false;
private:
#ifdef ASHEN_DIRECT_RENDERER
    struct GpuTimer;
    GpuTimer* timer_=nullptr;
#endif
    double start_=0,previous_=0,cpuStart_=-1,updateSum_=0;
    std::vector<double> frames_;
    unsigned query_=0;
    bool issued_=false,measuring_=false;
    double gpuSum_=0;
    unsigned gpuCount_=0;
};
