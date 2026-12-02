#include "render/GraphicsSettings.h"
#include <algorithm>
#include <istream>
#include <ostream>
#include <string>
#include <cmath>

namespace {
constexpr RenderQuality profiles[] = {
    {.textures=0,.shadows=0,.renderScale=0,.contactShading=0,.fog=1,.bloom=0,.rays=0,.bounce=0,.antialias=0,.shadowFilter=0},
    {.textures=1,.shadows=1,.renderScale=1,.contactShading=1,.fog=1,.bloom=1,.rays=1,.bounce=0,.antialias=1},
    {},
    {.textures=3,.shadows=3,.renderScale=3,.contactShading=1,.fog=1,.bloom=3,.rays=3,.bounce=3,.antialias=1,.shadowFilter=2}
};
struct Field { const char* name; int GraphicsSettings::*member; int min, max; };
constexpr Field fields[] = {
    {"viewDistance",&GraphicsSettings::viewDistance,0,int(GraphicsSettings::ViewChunks.size())-1},{"bodyView",&GraphicsSettings::bodyView,0,1},{"dlss",&GraphicsSettings::dlss,0,3},{"rayShadows",&GraphicsSettings::rayShadows,0,1},
    {"textures",&GraphicsSettings::textures,0,3},{"shadows",&GraphicsSettings::shadows,0,3},
    {"renderScale",&GraphicsSettings::renderScale,0,4},{"contactShading",&GraphicsSettings::contactShading,0,1},
    {"clouds",&GraphicsSettings::clouds,0,2},{"fog",&GraphicsSettings::fog,0,1},{"bloom",&GraphicsSettings::bloom,0,3},
    {"rays",&GraphicsSettings::rays,0,3},{"bounce",&GraphicsSettings::bounce,0,3},
    {"antialias",&GraphicsSettings::antialias,0,1},{"aspect",&GraphicsSettings::aspect,0,4},
    {"textureFilter",&GraphicsSettings::textureFilter,0,3},{"shadowFilter",&GraphicsSettings::shadowFilter,0,2},
    {"aoRadius",&GraphicsSettings::aoRadius,0,2},{"frameCap",&GraphicsSettings::frameCap,0,5},{"vsync",&GraphicsSettings::vsync,0,1},
    {"borderless",&GraphicsSettings::borderless,0,1},{"windowWidth",&GraphicsSettings::windowWidth,800,7680},
    {"windowHeight",&GraphicsSettings::windowHeight,540,4320},{"sharpness",&GraphicsSettings::sharpness,0,4},
    {"exposure",&GraphicsSettings::exposure,0,2},{"cameraMotion",&GraphicsSettings::cameraMotion,0,1},
    {"cursorLook",&GraphicsSettings::cursorLook,0,1},{"showFps",&GraphicsSettings::showFps,0,1}
};
}
int GraphicsSettings::Preset() const {
    for(int i=0;i<4;++i) if(static_cast<const RenderQuality&>(*this)==profiles[i]) return i;
    return 4;
}
void GraphicsSettings::SetPreset(int index) { static_cast<RenderQuality&>(*this)=profiles[std::clamp(index,0,3)]; }
Rectangle GraphicsSettings::Viewport() const {
    const float ww=static_cast<float>(std::max(1,GetScreenWidth())), wh=static_cast<float>(std::max(1,GetScreenHeight()));
    const float ratios[]{ww/wh,16.f/9,16.f/10,21.f/9,4.f/3};
    const float ratio=ratios[aspect], w=std::round(std::min(ww,wh*ratio)), h=std::round(std::min(wh,ww/ratio));
    return {std::floor((ww-w)*.5f),std::floor((wh-h)*.5f),w,h};
}
std::vector<int> GraphicsSettings::WindowWidths() const {
    std::vector<int> widths;
    const int monitor=GetCurrentMonitor();
    for(int width : {960,1280,1600,1920,2560,3840}) {
        if(width<=GetMonitorWidth(monitor) && width*9/16<=GetMonitorHeight(monitor)) widths.push_back(width);
    }
    if(widths.empty()) widths.push_back(960);
    return widths;
}
void GraphicsSettings::ApplyDisplay() const {
    if (borderless!=static_cast<int>(IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))) ToggleBorderlessWindowed();
    if (!borderless) {
        const int monitor=GetCurrentMonitor();
        const int w=std::min(windowWidth,GetMonitorWidth(monitor)), h=std::min(windowHeight,GetMonitorHeight(monitor));
        if(GetScreenWidth()!=w || GetScreenHeight()!=h) SetWindowSize(w,h);
    }
    if(vsync) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(FrameCaps[frameCap]);
}
void GraphicsSettings::Load(std::istream& in) {
    std::string key;
    if(!(in>>key)) return;
    if(key!="AWG2") {
        int fogOld,bloomOld,cam,ev,ao;
        if((key=="0" || key=="1") && in>>fogOld>>bloomOld>>cam>>ev>>ao) {
            shadows=key=="1"?2:0; fog=fogOld!=0; bloom=bloomOld?2:0;
            cameraMotion=cam!=0; exposure=std::clamp(ev,0,2); contactShading=ao!=0;
        }
        return;
    }
    int value;
    while(in>>key>>value) for(const Field& f:fields) if(key==f.name && value>=f.min && value<=f.max) this->*f.member=value;
}
void GraphicsSettings::Save(std::ostream& out) const {
    out<<"AWG2\n";
    for(const Field& f:fields) out<<f.name<<' '<<this->*f.member<<'\n';
}
