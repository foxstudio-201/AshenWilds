#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include "core/SpatialAudio.h"
#include <array>
#include <map>
#include <string>
#include <vector>

class GameAudio {
public:
    enum Cue { UI, Jump, Strike, Hurt, Brush, Petals, Splash, Stroke, Pickup, Discovery };
    enum class BlockAction { Hit, Break, Place };
    void Initialize();
    void SetLevels(int music,int effects,int environment);
    void Update(float dt,const wilds::VoxelWorld* world,bool submerged,float exposure,float rain,float gale,float vortex,float kiln,Vector3 kilnPoint);
    void Listen(Camera3D camera,int surround,int width,int headphones,int ears);
    void ResetScene();
    void IgniteKiln(Vector3 source);
    void HammerStrike(bool clean,Vector3 source);
    void Thunder(float volume,Vector3 source);
    void Play(Cue cue,float volume=1);
    void DragonCue(const wilds::DragonSound& cue);
    void OriginCue(int index);
    void Narrate(int line);
    void EndOrigin();
    void Footstep(wilds::Block material,float speed,Vector3 source);
    void BlockSound(wilds::Block material,BlockAction action,wilds::Cell cell);
    void Close();
private:
    struct Clip { std::string path; Sound sound{}; bool loaded=false; float environmentLevel=-1.f; };
    struct Bank { std::vector<Clip> clips; unsigned next=0; };
    struct Ambience { std::string name; Music stream{}; float gain=0; };
    std::map<std::string,Bank> banks_;
    void Event(const std::string& name,float volume,float pitch=1,const Vector3* source=nullptr,float range=32.f,bool environment=false);
    SpatialAudio spatial_;
    bool spatialReady_=false;
    Vector3 listenerEye_{};
    float UpdateWind(float dt,const wilds::VoxelWorld* world,float exposure,float duck);
    void UpdateAmbience(float dt,const char* name,float volume);
    std::array<Ambience,2> ambience_{};
    float musicGain_=1,effectsGain_=1,environmentGain_=1,wet_=0,windLevel_=0;
    float callDelay_=2.5f;
    unsigned callSequence_=0;
    bool ready_=false;
    unsigned sequence_=0;
    std::array<Sound,3> voice_{};
    int speaking_=-1;
    std::array<Music,7> music_{};
    std::array<float,4> weatherVolume_{};
};
