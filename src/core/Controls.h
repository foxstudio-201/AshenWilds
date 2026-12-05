#pragma once
#include "raylib.h"
#include <array>
#include <filesystem>
#include <string>

struct InputAction {int key,pad;const char* title;};
class Controls {
public:
    enum Gameplay { Forward=19, Reverse, StrafeLeft, StrafeRight, Jump, Descend, Sprint, Break, Place, Interact, Material, Pause, Inventory, Perspective, Orbit, WorldMap, DropItem, Chat, PreviousSlot, ActionCount };
    static constexpr int Count=ActionCount;
    // Input codes keep the primary key, click or scroll separate from its modifier mask.
    static constexpr int MouseBase=512, WheelUp=520, WheelDown=521, PrimaryMask=1023;
    static constexpr int Shift=1<<10, Ctrl=1<<11, Alt=1<<12, Super=1<<13;
    static int CaptureGesture(int& pendingModifier);
    bool GameInput(Gameplay action,bool held=false) const;
    static const std::array<InputAction,Count> Defaults;
    Controls();
    void Poll();
    bool Pressed(int original,bool typing=false) const;
    bool Bind(int action,int code,bool pad);
    void Reset(bool pad);
    void ResetGameplay(bool pad);
    bool Load(const std::filesystem::path& path);
    bool Save(const std::filesystem::path& path) const;
    int ButtonPressed() const;
    int BindingCode(int action,bool pad)const{return (pad?buttons_:keys_)[action];}
    std::string Binding(int action,bool pad) const;
    const char* Device() const;
    int language=0,deadzone=30;
private:
    std::array<int,Count> keys_,buttons_;
    int device_=-1,axisKey_=0,lastDir_=0;
    double repeatAt_=0;
};
