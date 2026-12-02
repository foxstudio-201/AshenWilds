#pragma once
#include "raylib.h"
#include <iosfwd>
#include <array>
#include <vector>

struct RenderQuality {
    int textures=2, shadows=2, renderScale=2, contactShading=1, fog=1;
    int bloom=2, rays=2, bounce=2, antialias=1;
    int textureFilter=0, shadowFilter=1, aoRadius=1;
    bool operator==(const RenderQuality&) const = default;
};

struct GraphicsSettings : RenderQuality {
    int aspect=0, frameCap=1, vsync=1, borderless=0, windowWidth=1280, windowHeight=720;
    static constexpr std::array<int,10> ViewChunks{2,3,4,5,8,12,16,20,24,32};
    int viewDistance=2,clouds=1;
    int dlss=0,rayShadows=0,bodyView=0;
    int sharpness=1, exposure=1, cameraMotion=1, cursorLook=1, showFps=0;
    static constexpr std::array<int,6> FrameCaps{30,60,90,120,144,0};
    static constexpr std::array<int,5> ScalePercent{60,80,100,125,150};
    static constexpr std::array<int,4> ShadowPixels{0,512,1024,2048};

    int Preset() const;
    void SetPreset(int index);
    Rectangle Viewport() const;
    std::vector<int> WindowWidths() const;
    void ApplyDisplay() const;
    void Load(std::istream& in);
    void Save(std::ostream& out) const;
};
