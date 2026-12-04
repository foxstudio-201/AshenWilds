#pragma once
#include <algorithm>
#include <cmath>

namespace wilds::atmosphere {
// Altitude is measured in world blocks. Keep this independent of the block storage range.
inline float altitudeBlend(float altitude,float start,float end){
    const float t=std::clamp((altitude-start)/(end-start),0.f,1.f);
    return t*t*(3.f-2.f*t);
}
inline constexpr float lower=1500.f, upper=2700.f, vacuum=3000.f;
inline float spaceFraction(float altitude){return altitudeBlend(altitude,lower,vacuum);}
inline float gravityFraction(float altitude){
    const float t=std::clamp((vacuum-altitude)/(vacuum-upper),0.f,1.f);
    return t*t*(3.f-2.f*t);
}

// Same representable coordinate domain used by the horizontal voxel grid.
inline bool validAltitude(float y){return std::isfinite(y)&&std::abs(y)<8388607.f;}

// Weak directional control in vacuum. Releasing a control preserves velocity on that axis.
inline float drift(float velocity,float input,float speed,float acceleration,float dt){
    if(std::abs(input)<.0001f)return velocity;
    const float remaining=speed-std::copysign(1.f,input)*velocity;
    return velocity+std::copysign(std::min(std::max(0.f,remaining),std::abs(input)*acceleration*dt),input);
}
}
