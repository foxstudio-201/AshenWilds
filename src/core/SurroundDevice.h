#pragma once
#include <memory>
#include <cstdint>

// Interleaved floating point PCM. The channel mask follows the WAVE speaker bit order.
using SpatialRender = void(*)(void*,float*,unsigned,uint32_t);
class SurroundDevice {
public:
    virtual ~SurroundDevice()=default;
    static std::unique_ptr<SurroundDevice> Open(void* context,SpatialRender render);
};
