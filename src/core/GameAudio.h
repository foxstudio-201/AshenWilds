#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include <array>
class GameAudio {
public:
    enum Cue { UI, Jump, Strike, Hurt, Brush, Petals, Splash, Stroke, Stone, Gravel, Sand, Mud, Loam, Grass, Snow, Wood, Leaves, Metal, DeepStone, Bedrock, Needles, Shrine, Flagstone, Carved, Count };
    void Initialize();
    void Update(float dt,bool playing,bool submerged,float rain,float gale,float vortex);
    void Thunder(float volume);
    void Play(Cue cue,float volume=1);
    void DragonCue(const wilds::DragonSound& cue,const wilds::Traveler& listener);
    void OriginCue(int index);
    void Narrate(int line);
    void EndOrigin();
    void Footstep(wilds::Block material,float speed);
    void Close();
private:
    std::map<std::string,Sound> dragonSounds_;
    bool ready_=false;float wet_=0;unsigned sequence_=0;
    std::array<std::array<Sound,3>,Count> sounds_{};
    std::array<Sound,4> origin_{};
    std::array<Sound,3> voice_{};
    int speaking_=-1;
    std::array<Music,6> music_{};
    std::array<Sound,2> thunder_{};
    std::array<float,3> weatherVolume_{};
};
