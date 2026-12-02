#pragma once
#include "raylib.h"
#include <array>
#include <filesystem>
#include <string>

struct InputAction {int key,pad;const char* title;};
class Controls {
public:
    enum Gameplay { Forward=19, Reverse, StrafeLeft, StrafeRight, Jump, Descend, Sprint, Break, Place, Interact, Material, Pause, Inventory, Perspective, Orbit, WorldMap, DropItem, Chat, ActionCount };
    static constexpr int Count=ActionCount;
    bool GameInput(Gameplay action,bool held=false) const;
    static const std::array<InputAction,Count> Defaults;
    Controls();
    void Poll();
    bool Pressed(int original,bool typing=false) const;
    bool Bind(int action,int code,bool pad);
    void Reset(bool pad);
    bool Load(const std::filesystem::path& path);
    bool Save(const std::filesystem::path& path) const;
    int ButtonPressed() const;
    std::string Binding(int action,bool pad) const;
    const char* Device() const;
    int language=0,deadzone=30;
private:
    std::array<int,Count> keys_,buttons_;
    int device_=-1,axisKey_=0,lastDir_=0;
    double repeatAt_=0;
};
