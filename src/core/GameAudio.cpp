#include "core/GameAudio.h"
#include <algorithm>
#include <cmath>
void GameAudio::Initialize(){
    InitAudioDevice();ready_=IsAudioDeviceReady();if(!ready_)return;
    const char* names[]={"ui","jump","strike","damage","brush","petals","splash","stroke","step_stone","step_gravel","step_sand","step_mud","step_loam","step_grass","step_snow","step_wood","step_leaves","step_metal","step_deep","step_bedrock","step_pine","step_shrine","step_flagstone","step_carved"};
    for(int i=0;i<Count;++i){
        auto& group=sounds_[i];
        group[0]=LoadSound(TextFormat("assets/audio/%s.wav",names[i]));
        for(int n=1;n<3;++n)group[n]=LoadSound(TextFormat("assets/audio/%s_%d.wav",names[i],n+1));
    }
    const char* effects[]={"collision","accretion","rebirth","starfall"};
    for(int i=0;i<4;++i)origin_[i]=LoadSound(TextFormat("assets/audio/genesis/%s.wav",effects[i]));
    for(int i=0;i<3;++i)voice_[i]=LoadSound(TextFormat("assets/audio/genesis/en_%d.wav",i+1));
    const char* tracks[]={"cathedral_in_the_forest.ogg","wind.wav","submerged.wav","weather/rain.wav","weather/gale.wav","weather/vortex.wav"};
    for(int i=0;i<int(music_.size());++i){auto& m=music_[i];m=LoadMusicStream(TextFormat("assets/audio/%s",tracks[i]));
        if(IsMusicValid(m)){m.looping=true;SetMusicVolume(m,i==0?.2f:0.f);PlayMusicStream(m);}}
    for(int i=0;i<2;++i)thunder_[i]=LoadSound(TextFormat("assets/audio/weather/thunder_%d.wav",i+1));
    TraceLog(LOG_INFO,"AUDIO: %d Foley cues, music/wind/underwater streams %d%d%d",Count,IsMusicValid(music_[0]),IsMusicValid(music_[1]),IsMusicValid(music_[2]));
}
void GameAudio::Update(float dt,bool playing,bool submerged,float rain,float gale,float vortex){
    if(!ready_)return;
    wet_+=((submerged?1.f:0.f)-wet_)*(1-std::exp(-6*std::min(dt,.2f)));
    float volumes[]={playing?.16f-.07f*wet_:.24f,playing?.115f*(1-wet_):.035f,wet_*.27f};
    float target[]={rain*.56f,gale*.52f,vortex*.64f};
    for(int i=0;i<int(music_.size());++i)if(IsMusicValid(music_[i])){
        float volume=0;
        if(i<3)volume=volumes[i];
        else{
            auto& gain=weatherVolume_[i-3];
            gain+=((playing?target[i-3]*(1-.92f*wet_):0)-gain)*(1-std::exp(-4*dt));volume=gain;
        }
        UpdateMusicStream(music_[i]);SetMusicVolume(music_[i],volume*(speaking_>=0?.32f:1.f));
    }
}
void GameAudio::Thunder(float volume){
    if(!ready_)return;
    auto s=thunder_[sequence_++%2];
    if(IsSoundValid(s)){SetSoundVolume(s,volume);PlaySound(s);}
}
void GameAudio::Play(Cue cue,float volume){
    if(!ready_)return;auto sound=sounds_[cue][sequence_++%3];if(!IsSoundValid(sound))return;
    SetSoundPitch(sound,cue==UI?1.f:.94f+float((sequence_*17)%13)*.01f);SetSoundVolume(sound,std::min(1.f,volume*.57f));PlaySound(sound);
}
void GameAudio::OriginCue(int i){
    if(ready_&&i>=0&&i<4&&IsSoundValid(origin_[i])){SetSoundVolume(origin_[i],.76f);PlaySound(origin_[i]);}
}
void GameAudio::Narrate(int line){
    if(!ready_)return;
    if(speaking_>=0&&IsSoundValid(voice_[speaking_]))StopSound(voice_[speaking_]);
    speaking_=line;
    if(IsSoundValid(voice_[speaking_])){SetSoundVolume(voice_[speaking_],.84f);PlaySound(voice_[speaking_]);}
}
void GameAudio::EndOrigin(){
    if(!ready_)return;
    for(auto cue:origin_)if(IsSoundValid(cue))StopSound(cue);
    if(speaking_>=0&&IsSoundValid(voice_[speaking_]))StopSound(voice_[speaking_]);
    speaking_=-1;
}
void GameAudio::Footstep(wilds::Block b,float speed){
    using B=wilds::Block;Cue cue=Stone;
    b=wilds::BuildingMaterial(b);
    switch(b){case B::Sand:cue=Sand;break;case B::Mud:cue=Mud;break;case B::Gravel:cue=Gravel;break;case B::Grass:cue=Grass;break;
    case B::Soil:cue=Loam;break;case B::Snow:cue=Snow;break;case B::Wood:cue=Wood;break;case B::Pine:cue=Needles;break;case B::Leaves:cue=Leaves;break;
    case B::BranchE:case B::BranchN:case B::BranchW:case B::BranchS:cue=Wood;break;
    case B::RootE:case B::RootN:case B::RootW:case B::RootS:cue=Wood;break;
    case B::Deep:cue=DeepStone;break;case B::Bedrock:cue=Bedrock;break;case B::Shrine:cue=Shrine;break;
    case B::Flagstone:cue=Flagstone;break;case B::Carved:cue=Carved;break;case B::Ore:cue=Metal;break;default:break;}
    if(b==wilds::RiverClay)cue=Mud;
    if(wilds::TreePart(b)||wilds::IsTrunk(b)||b==wilds::WoodPlanks)cue=Wood;
    if(wilds::ForestBlock(b)&&wilds::IsCanopy(b))cue=wilds::SpeciesOf(b)==wilds::TreeSpecies::Fir?Needles:Leaves;
    if(b!=B::Air)Play(cue,std::clamp(speed*.16f,.19f,1.f));
}
void GameAudio::DragonCue(const wilds::DragonSound& cue,const wilds::Traveler& listener){
    if(!ready_)return;
    float dx=cue.x-listener.x,dz=cue.z-listener.z,dy=cue.y-listener.y;
    bool flap=cue.call==wilds::DragonCall::Flap;
    float range=flap?32.f:44.f;
    float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(distance>=range)return;
    std::string clip;
    if(flap)clip=std::string(cue.breed==1?"gronckle":"deadly_nadder")+"/flap_"+std::to_string(1+cue.variant%4);
    else{
        const char* call=cue.call==wilds::DragonCall::Growl?"growl":cue.call==wilds::DragonCall::Hurt?"hurt":"death";
        clip=std::string("stinger/")+call+(cue.variant%2?"_alt":"");
    }
    if(!dragonSounds_.contains(clip))dragonSounds_[clip]=LoadSound(("assets/audio/dragons/"+clip+".wav").c_str());
    auto sound=dragonSounds_.at(clip);
    if(!IsSoundValid(sound)||IsSoundPlaying(sound))return;
    float gain=1-distance/range;
    SetSoundVolume(sound,gain*gain*(flap?.52f:.68f));
    SetSoundPan(sound,.5f-.45f*std::clamp((dx*std::cos(listener.yaw)+dz*std::sin(listener.yaw))/std::max(1.f,distance),-1.f,1.f));
    PlaySound(sound);
}
void GameAudio::Close(){for(auto [_,s]:dragonSounds_)if(IsSoundValid(s))UnloadSound(s);dragonSounds_.clear();if(!ready_)return;for(auto m:music_)if(IsMusicValid(m))UnloadMusicStream(m);
    for(auto& group:sounds_)for(auto sound:group)if(IsSoundValid(sound))UnloadSound(sound);
    for(auto s:origin_)if(IsSoundValid(s))UnloadSound(s);
    for(auto s:voice_)if(IsSoundValid(s))UnloadSound(s);
    for(auto s:thunder_)if(IsSoundValid(s))UnloadSound(s);
    CloseAudioDevice();ready_=false;
}
