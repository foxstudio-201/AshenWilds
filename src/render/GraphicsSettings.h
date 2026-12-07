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
    static constexpr std::array<int,11> LegacyViewChunks{2,3,4,5,8,12,16,20,24,32,40};
    static constexpr int BaseViewChunks=1024, MaximumViewChunks=4096;
    int viewDistance=4,clouds=1,treeFelling=0;
    int dlss=0,rayShadows=0,bodyView=0;
    int sharpness=1, exposure=1, cameraMotion=1, cursorLook=1, showFps=0;
    static constexpr std::array<int,6> FrameCaps{30,60,90,120,144,0};
    static constexpr std::array<int,5> ScalePercent{60,80,100,125,150};
    static constexpr std::array<int,4> ShadowPixels{0,512,1024,2048};

    int leafDensity=100, leafRadius=128, branchRadius=64, grassDensity=100, localShadows=1;
    int cloudShadows=1, cloudShadowQuality=1, waterReflection=1, waterSharpness=100;
    int puddleRadius=17, puddleReflection=1, puddleSharpness=100;
    int stormEffects=1, stormIntensity=100, tornadoEffects=1, tornadoIntensity=100;
    int debrisEffects=1, debrisDensity=65, debrisThrow=60, floatingMist=1, mistDensity=45;
    int discordPresence=1;
    int brightness=50, musicVolume=100, soundVolume=100, environmentVolume=100;
    int surround=1, surroundWidth=85, headphoneAudio=1, earStrength=75;
    int mouseSpeed=100, padSpeed=100, invertMouse=0, invertPad=0;
    float BrightnessGain() const;
    int Preset() const;
    void SetPreset(int index);
    Rectangle Viewport() const;
    std::vector<int> WindowWidths() const;
    void ApplyDisplay() const;
    void Load(std::istream& in);
    void Save(std::ostream& out) const;
};
