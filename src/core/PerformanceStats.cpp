#include "core/PerformanceStats.h"
#include "render/HardwareFX.h"
#include "glad.h"
#include <algorithm>
#include <cmath>
#include <thread>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <ctime>
#endif

namespace {
double processSeconds(){
#ifdef _WIN32
    FILETIME created,exited,kernel,user;
    if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return -1;
    auto seconds=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32|t.dwLowDateTime)*1.e-7;};
    return seconds(kernel)+seconds(user);
#else
    return double(std::clock())/CLOCKS_PER_SEC;
#endif
}
}

void PerformanceStats::BeginGpu(){
    if(!glGetQueryObjectui64v)return;
    if(!query_)glGenQueries(1,&query_);
    if(issued_){
        GLint ready=0;glGetQueryObjectiv(query_,GL_QUERY_RESULT_AVAILABLE,&ready);
        if(!ready)return;
        GLuint64 nanos=0;glGetQueryObjectui64v(query_,GL_QUERY_RESULT,&nanos);
        gpuSum_+=double(nanos)*1.e-6;++gpuCount_;issued_=false;
    }
    glBeginQuery(GL_TIME_ELAPSED,query_);measuring_=true;
}
void PerformanceStats::EndGpu(){
    if(measuring_){glEndQuery(GL_TIME_ELAPSED);issued_=true;measuring_=false;}
}
void PerformanceStats::ReleaseGpu(){
    if(query_)glDeleteQueries(1,&query_);
    query_=0;issued_=false;
}
void PerformanceStats::Reset(){
    previous_=start_=updateSum_=fps=gpuSum_=0;gpuCount_=0;gpuMs=-1;
    frames_.clear();
}
void PerformanceStats::Sample(double now,double updateMs,const HardwareFX& hardware){
    if(!previous_){start_=previous_=now;cpuStart_=processSeconds();return;}
    frames_.push_back((now-previous_)*1000);
    previous_=now;
    updateSum_+=updateMs;
    const double elapsed=now-start_;
    if(elapsed<.5)return;
    fps=frames_.size()/elapsed;
    frameMs=1000/fps;
    update=updateSum_/frames_.size();
    if(gpuCount_)gpuMs=gpuSum_/gpuCount_;
    gpuSum_=0;gpuCount_=0;
    auto percentile=frames_.begin()+static_cast<size_t>(std::ceil(.95*frames_.size()))-1;
    std::nth_element(frames_.begin(),percentile,frames_.end());p95=*percentile;
    const double cpu=processSeconds();
    cpuPercent=cpuStart_>=0&&cpu>=cpuStart_?100*(cpu-cpuStart_)/(elapsed*std::max(1u,std::thread::hardware_concurrency())):-1;
    cpuStart_=cpu;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters)))ram=counters.WorkingSetSize;
#endif
    hasVram=hardware.VideoMemory(vram,budget);
    start_=now;frames_.clear();updateSum_=0;
}
