#include "core/GameAudio.h"
#include "world/LunarOrbits.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string_view>

namespace {
constexpr const char* audioRoot="assets/audio/dsurround/";
Music loop(const std::string& name){
    const std::string path=name=="rain"?"assets/audio/weather/rain.wav":audioRoot+std::string("loops/")+name+".ogg";
    auto stream=LoadMusicStream(path.c_str());
    if(IsMusicValid(stream)){stream.looping=true;SetMusicVolume(stream,0);PlayMusicStream(stream);}
    return stream;
}
const char* surface(wilds::Block b){
    using namespace wilds;
    b=BuildingMaterial(b);
    if(BenchPart(b)||IsTrunk(b)||TreePart(b)||IsTorch(b)||b==WoodPlanks||b==StrippedLog||b==StickItem)return "wood";
    if(SteelPart(b))return "metal";
    if(KilnPart(b)||b==RiverClay||b==Block::Mud)return "mud";
    if(IsIce(b))return "ice";
    if(IsPlant(b)||IsCanopy(b)||IsCactus(b))return "leaves";
    const int mineral=MineralIndex(b);
    if(GlassMineral(mineral)||(mineral>=5&&mineral<=8)||(mineral>=11&&mineral<=14))return "glass";
    if((mineral>=0&&mineral<5)||mineral==10)return "metal";
    if(b==StoneFragments||b==Block::Gravel||b==Cobblestone)return "gravel";
    if(b==Block::Flagstone||b==Block::Carved||b==Block::Shrine||b==Marble||b==Quartzite)return "masonry";
    if(b==Block::Grass)return "grass";
    if(b==Block::Soil)return "earth";
    if(b==Block::Sand)return "sand";
    if(b==Block::Snow)return "snow";
    if(b==Block::Water)return "water";
    if(b==TerrainLava)return "lava";
    return "stone";
}
struct Soundscape {const char* bed="";const char* call=nullptr;const char* alternate=nullptr;};
Soundscape landscape(wilds::Habitat habitat,bool night){
    using wilds::Habitat;
    switch(habitat){
    case Habitat::Beach:return {"shore",night?nullptr:"gull"};
    case Habitat::Ocean:return {"ocean",night?nullptr:"gull"};
    case Habitat::River:return {"river",night?"frogs":"loon",night?"bullfrog":"songbird"};
    case Habitat::Marsh:return {"marsh",night?"bullfrog":"frogs",night?"frogs":"loon"};
    case Habitat::Taiga:return {night?"night":"pine_forest",night?"owl":"woodpecker",night?nullptr:"songbird"};
    case Habitat::Forest:return {night?"night":"forest",night?"owl":"songbird",night?nullptr:"woodpecker"};
    case Habitat::Jungle:return {night?"deep_crickets":"jungle",night?"frogs":"primate",night?"owl":"songbird"};
    case Habitat::Savanna:return {night?"savanna_night":"savanna_day",night?"cricket":"dove",night?nullptr:"hawk"};
    case Habitat::Desert:return {"",night?"coyote":"hawk"};
    case Habitat::Alpine:case Habitat::Rocky:return {"",night?nullptr:"hawk"};
    case Habitat::Meadow:case Habitat::Plains:return {night?"night":"plains",night?"cricket":"songbird",night?nullptr:"bee"};
    default:return {};
    }
}
}
void GameAudio::Initialize(){
    InitAudioDevice();ready_=IsAudioDeviceReady();if(!ready_)return;
    std::ifstream list(std::string(audioRoot)+"events.tsv");
    std::string event,path;
    while(list>>event>>path)banks_[event].clips.push_back({audioRoot+path});
    for(const char* breed:{"gronckle","deadly_nadder"})for(int variant=1;variant<=4;++variant){
        std::string flap=std::string(breed)+"/flap_"+std::to_string(variant);
        banks_[flap].clips.push_back({"assets/audio/dragons/"+flap+".wav"});
    }
    TraceLog(banks_.empty()?LOG_WARNING:LOG_INFO,"AUDIO: loaded %d surround event banks",int(banks_.size()));
    for(int i=0;i<3;++i)voice_[i]=LoadSound(TextFormat("assets/audio/genesis/en_%d.wav",i+1));
    music_[0]=LoadMusicStream("assets/audio/cathedral_in_the_forest.ogg");
    if(IsMusicValid(music_[0])){music_[0].looping=true;SetMusicVolume(music_[0],.2f*musicGain_);PlayMusicStream(music_[0]);}
    spatialReady_=spatial_.Open();
    const char* tracks[]={"wind","underwater","rain","gale","vortex","fire"};
    for(size_t i=0;i<std::size(tracks);++i)if(i<4||!spatialReady_)music_[i+1]=loop(tracks[i]);
}
void GameAudio::SetLevels(int music,int effects,int environment){
    musicGain_=music*.01f;
    float level=environment*.01f;
    if(level==environmentGain_&&effectsGain_==effects*.01f)return;
    effectsGain_=effects*.01f;environmentGain_=level;
    spatial_.SetEnvironmentLevel(level);
    for(auto& [name,bank]:banks_)for(auto& clip:bank.clips)
        if(clip.environmentLevel>=0&&IsSoundValid(clip.sound))
            SetSoundVolume(clip.sound,clip.environmentLevel*effectsGain_*level);
}
void GameAudio::Event(const std::string& name,float volume,float pitch,const Vector3* source,float range,bool environment){
    if(!ready_||volume*effectsGain_*(environment?environmentGain_:1.f)<=.0001f)return;
    auto found=banks_.find(name);
    if(found==banks_.end())return;
    auto& bank=found->second;
    auto& clip=bank.clips[bank.next++%bank.clips.size()];
    if(source&&spatialReady_&&spatial_.Emit(clip.path,*source,range,volume,pitch,0,environment))return;
    if(!clip.loaded){clip.sound=LoadSound(clip.path.c_str());clip.loaded=true;}
    if(!IsSoundValid(clip.sound))return;
    clip.environmentLevel=environment?volume:-1.f;
    SetSoundVolume(clip.sound,effectsGain_*std::clamp(volume,0.f,1.f)*(environment?environmentGain_:1.f));
    SetSoundPitch(clip.sound,pitch);
    SetSoundPan(clip.sound,.5f);
    PlaySound(clip.sound);
}
void GameAudio::UpdateAmbience(float dt,const char* name,float volume){
    bool present=false;
    for(auto& a:ambience_){
        bool use=a.name==name&&*name;
        present|=use;
        a.gain+=((use?volume:0)-a.gain)*(1-std::exp(-1.6f*dt));
        if(!IsMusicValid(a.stream))continue;
        if(!use&&a.gain<.0008f){UnloadMusicStream(a.stream);a={};continue;}
        SetMusicVolume(a.stream,a.gain*effectsGain_*environmentGain_);
        UpdateMusicStream(a.stream);
    }
    if(!present&&*name&&volume>.001f){
        for(auto& a:ambience_)if(a.name.empty()){a.name=name;a.stream=loop(name);break;}
    }
}
float GameAudio::UpdateWind(float dt,const wilds::VoxelWorld* world,float exposure,float duck){
    std::array<float,3> velocity{};
    if(world)velocity=world->AirVelocity(listenerEye_.x,listenerEye_.y,listenerEye_.z);
    float speed=std::hypot(velocity[0],velocity[1],velocity[2]);
    float target=std::min(.52f,.058f*speed)*exposure*(1-wet_);
    windLevel_+=(target-windLevel_)*(1-std::exp(-2*dt));
    if(spatialReady_&&world&&speed>.01f&&windLevel_>.0005f){
        float offset=5.f/speed;
        Vector3 upwind{listenerEye_.x-offset*velocity[0],listenerEye_.y-offset*velocity[1],listenerEye_.z-offset*velocity[2]};
        if(spatial_.Emit(std::string(audioRoot)+"loops/wind.ogg",upwind,48.f,1.23f*windLevel_*duck,1,3,true))return 0;
    }
    spatial_.StopLoop(3);
    return windLevel_;
}
void GameAudio::Update(float dt,const wilds::VoxelWorld* world,bool submerged,float exposure,float rain,float gale,float vortex,float kiln,Vector3 kilnPoint){
    if(!ready_)return;
    if(speaking_>=0&&!IsSoundPlaying(voice_[speaking_]))speaking_=-1;
    wet_+=((submerged?1.f:0.f)-wet_)*(1-std::exp(-6*std::min(dt,.2f)));
    const float air=world?1-wilds::atmosphere::spaceFraction(world->player.y):0;
    const float duck=speaking_>=0?.32f:1.f;
    float volumes[]={world?.16f-.07f*wet_:.24f,UpdateWind(dt,world,exposure,duck),wet_*.27f};
    float target[]={rain*.56f,gale*.52f,vortex*.64f,kiln*.67f};
    for(int i=0;i<int(music_.size());++i)if(IsMusicValid(music_[i])){
        float volume=0;
        if(i<3)volume=volumes[i];
        else{
            auto& gain=weatherVolume_[i-3];
            gain+=((world?target[i-3]*(1-.92f*wet_):0)-gain)*(1-std::exp(-4*dt));volume=gain;
        }
        UpdateMusicStream(music_[i]);SetMusicVolume(music_[i],volume*(i==0?musicGain_:effectsGain_*(i==6?1.f:environmentGain_))*duck);
    }
    if(spatialReady_&&world&&vortex>.001f&&world->vortex.power>.01f)
        spatial_.Emit(std::string(audioRoot)+"loops/vortex.ogg",{world->vortex.x,world->vortex.y+4,world->vortex.z},145.f,vortex*.88f,1,1,true);
    else spatial_.StopLoop(1);
    if(spatialReady_&&world&&kiln>.001f)spatial_.Emit(std::string(audioRoot)+"loops/fire.ogg",kilnPoint,10.f, .80f,1,2);
    else spatial_.StopLoop(2);
    Soundscape place{};
    float habitatGain=0;
    if(world&&air>.01f&&!submerged){
        const auto& p=world->player;
        int x=int(std::floor(p.x)),z=int(std::floor(p.z));
        const auto column=world->At(x,z);
        float surfaceY=float(std::max<int>(column.height,world->SeaCell())+1);
        float clearance=p.y-surfaceY;
        bool cave=clearance<-4.f&&exposure<.20f&&world->recipe.terrain!=wilds::TerrainPreset::FloatingIslands;
        bool night=wilds::eaturm::solarDirection({p.x,p.y,p.z},world->OrbitalDay()).y<-.06f;
        place=cave?Soundscape{"cave","drip"}:landscape(column.habitat,night);
        habitatGain=cave?1.f:exposure*std::clamp(1.f-std::max(0.f,clearance-6.f)/32.f,0.f,1.f);
        habitatGain*=air*(1-wet_)*(1-.78f*std::max(rain,gale))*duck;
        if(environmentGain_>0&&habitatGain>.12f&&place.call&&(callDelay_-=dt)<=0){
            const uint32_t seed=uint32_t(world->recipe.seed)^uint32_t(uint64_t(world->recipe.seed)>>32);
            const uint32_t draw=wilds::Hash(x>>4,z>>4,seed+(++callSequence_));
            callDelay_=4.5f+float(draw%1100)*.01f;
            float angle=float((draw>>12)&1023)*(2*PI/1024);
            float radius=5.f+float((draw>>22)%9);
            Vector3 point{p.x+radius*std::cos(angle),p.y+1.f,p.z+radius*std::sin(angle)};
            const auto sourceColumn=world->At(int(std::floor(point.x)),int(std::floor(point.z)));
            const char* call=(place.alternate&&(draw&1))?place.alternate:place.call;
            const auto sourcePlace=landscape(sourceColumn.habitat,night);
            // Keep a voice on its own side of a biome boundary, including the shore.
            if(cave || (sourcePlace.call&&std::string_view(sourcePlace.call)==call)
                    || (sourcePlace.alternate&&std::string_view(sourcePlace.alternate)==call)){
                if(!cave)point.y=float(std::max<int>(sourceColumn.height,world->SeaCell()))+2.f;
                Event(std::string("environment.")+call,.50f*habitatGain,.95f+.01f*((draw>>9)%11),&point,40.f,true);
            }
        }
    }
    UpdateAmbience(dt,habitatGain>.001f?place.bed:"",.18f*habitatGain);
}
void GameAudio::ResetScene(){
    spatial_.Silence();callDelay_=2.5f;callSequence_=0;windLevel_=wet_=0;weatherVolume_={};
    for(auto& a:ambience_){if(IsMusicValid(a.stream))UnloadMusicStream(a.stream);a={};}
}
void GameAudio::Listen(Camera3D camera,int surround,int width,int headphones,int ears){
    listenerEye_=camera.position;
    spatial_.Listen(camera,surround?width*.01f:0.f,ears*.01f,headphones!=0,effectsGain_);
}
void GameAudio::HammerStrike(bool clean,Vector3 source){Event("hammer",clean?.90f:.73f,clean?1.05f:.84f,&source);}
void GameAudio::IgniteKiln(Vector3 source){Event("ignite",.72f,1,&source);}
void GameAudio::Thunder(float volume,Vector3 source){Event("thunder",volume,1,&source,340.f,true);}
void GameAudio::Play(Cue cue,float volume){
    const char* names[]={"ui","jump","swing","hurt","brush","petals","splash","stroke","pickup","discovery"};
    Event(names[cue],volume*.57f,cue==UI?1.f:.96f+float(++sequence_%9)*.01f);
}
void GameAudio::OriginCue(int index){
    if(index>=0&&index<4)Event("origin"+std::to_string(index),.76f);
}
void GameAudio::Narrate(int line){
    if(!ready_||line<0||line>=int(voice_.size()))return;
    if(speaking_>=0&&IsSoundValid(voice_[speaking_]))StopSound(voice_[speaking_]);
    speaking_=line;
    if(IsSoundValid(voice_[line])){SetSoundVolume(voice_[line],effectsGain_*.84f);PlaySound(voice_[line]);}
}
void GameAudio::EndOrigin(){
    if(!ready_)return;
    for(auto& [name,bank]:banks_)if(name.starts_with("origin"))
        for(auto& clip:bank.clips)if(IsSoundValid(clip.sound))StopSound(clip.sound);
    if(speaking_>=0&&IsSoundValid(voice_[speaking_]))StopSound(voice_[speaking_]);
    speaking_=-1;
}
void GameAudio::Footstep(wilds::Block b,float speed,Vector3 source){
    if(b==wilds::Block::Air)return;
    Event(std::string(surface(b))+(speed>4.7f?".run":".walk"),std::clamp(speed*.12f,.17f,.77f),1,&source,20.f);
}
void GameAudio::BlockSound(wilds::Block b,BlockAction action,wilds::Cell cell){
    Vector3 source{cell.x+.5f,cell.y+.5f,cell.z+.5f};
    if(b==wilds::Block::Air)return;
    const char* suffix=action==BlockAction::Hit?".hit":action==BlockAction::Place?".place":".break";
    Event(std::string(surface(b))+suffix, action==BlockAction::Hit?.48f:.73f,.97f+float(++sequence_%7)*.01f,&source);
}
void GameAudio::DragonCue(const wilds::DragonSound& cue){
    Vector3 source{cue.x,cue.y,cue.z};
    if(cue.call==wilds::DragonCall::Flap){
        std::string flap=std::string(cue.breed==1?"gronckle":"deadly_nadder")+"/flap_"+std::to_string(1+cue.variant%4);
        Event(flap,.52f,1.f,&source,32.f);
        return;
    }
    const char* sound=cue.call==wilds::DragonCall::Growl?"growl":cue.call==wilds::DragonCall::Hurt?"dragonHurt":"dragonDeath";
    Event(sound,.68f,.94f+.025f*(cue.variant%4),&source,44.f);
}
void GameAudio::Close(){
    if(!ready_)return;
    spatial_.Close();
    for(auto& a:ambience_){if(IsMusicValid(a.stream))UnloadMusicStream(a.stream);a={};}
    for(auto m:music_)if(IsMusicValid(m))UnloadMusicStream(m);
    for(auto& [name,bank]:banks_)for(auto& clip:bank.clips)if(IsSoundValid(clip.sound))UnloadSound(clip.sound);
    banks_.clear();
    for(auto s:voice_)if(IsSoundValid(s))UnloadSound(s);
    CloseAudioDevice();ready_=false;
}
