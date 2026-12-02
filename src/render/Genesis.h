#pragma once
#include "render/ReadingTimes.h"
namespace genesis {
constexpr float Impact=.85f,Capture=3.15f,Galaxy=6.75f,Rebirth=11.4f,Launch=15.4f,Landing=20.f,Speech=21.8f;
constexpr float Arrival=2.85f, DeathSky=3.6f, DeathEnd=8.6f;
// In seconds, including a short breath between the recorded lines. Text still advances on muted devices.

inline float LineStart(int line){float age=Speech;for(int i=0;i<line;++i)age+=Readings[i];return age;}
inline float Finish(){return LineStart(3);}
}
