#include "world/Weather.h"
#include "world/Atmosphere.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>

namespace wilds {
namespace {
std::string key(std::string word){
    for(char& c:word){
        if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(c==' ')c='_';
    }
    return word;
}
bool integer(const std::string& token,int& value){
    auto last=token.data()+token.size();
    auto result=std::from_chars(token.data(),last,value);
    return result.ec==std::errc{}&&result.ptr==last;
}
bool coordinate(const std::string& token,float origin,float& value){
    bool relative=token.starts_with('~');
    if(token=="~"){value=origin;return true;}
    auto last=token.data()+token.size();
    auto parsed=std::from_chars(token.data()+int(relative),last,value);
    if(parsed.ec!=std::errc{}||parsed.ptr!=last)return false;
    if(relative)value+=origin;
    return std::isfinite(value);
}
void execute(VoxelWorld& w,ChatEntry& e){
    std::istringstream stream(e.input.substr(1));
    std::vector<std::string> args;
    for(std::string token;stream>>token;)args.push_back(key(token));
    if(args.empty())args.emplace_back("help");
    const auto& cmd=args.front();const auto n=args.size();
    auto& p=w.player;
    auto usage=[&](const char* form){e.reply="Usage";e.detail=form;};
    if(cmd=="help"&&n==1){e.reply="World commands";e.detail="/gamemode  /time  /season  /weather  /give  /clear  /summon goblin  /tp  /where  /seed  /heal";return;}
    if(cmd=="gamemode"||cmd=="gm"){
        constexpr const char* modes[]={"survival","creative","adventure"};
        if(n==2)for(int i=0;i<3;++i)if(args[1]==modes[i]||args[1]==std::to_string(i)){
            w.recipe.mode=Mode(i);if(i!=int(Mode::Creative))p.flying=false;
            e.reply="Game mode";e.detail=modes[i];return;
        }
        usage("/gamemode survival | creative | adventure");return;
    }
    if(cmd=="summon"&&n==2&&args[1]=="goblin"){
        int x=int(std::floor(p.x+6*std::sin(p.yaw))),z=int(std::floor(p.z-6*std::cos(p.yaw)));
        int count=w.SpawnGoblinPack(x,z);
        e.reply=count?"Goblin":"No safe ground for a pack.";
        if(count)e.detail=std::to_string(count);
        return;
    }
    if(cmd=="season"){
        if(n==3&&args[1]=="set")for(int s=0;s<4;++s)if(args[2]==key(SeasonNames[s])){
            w.calendarDay=s*VoxelWorld::DaysPerSeason+VoxelWorld::DaysPerSeason/2;
            e.reply="Season";e.detail=SeasonNames[s];return;
        }
        if(n==2&&args[1]=="query"){e.reply="Season";e.detail=SeasonNames[w.SeasonIndex()];return;}
        usage("/season set spring | summer | autumn | winter");return;
    }
    if(cmd=="time"){
        if(n==3&&args[1]=="set"){
            int ticks=-1;
            if(args[2]=="day")ticks=1000;else if(args[2]=="noon")ticks=6000;
            else if(args[2]=="night")ticks=14000;else if(args[2]=="midnight")ticks=18000;
            else if(!integer(args[2],ticks))ticks=-1;
            if(ticks>=0&&ticks<24000){w.FastForwardTo(ticks*DaySeconds/24000.);e.reply="World time";e.detail=std::to_string(ticks);return;}
        }
        if(n==2&&args[1]=="query"){e.reply="World time";e.detail=std::to_string(int(w.dayTime*24000/DaySeconds));return;}
        usage("/time set day | noon | night | midnight | 0..23999  ·  /time query");return;
    }
    if(cmd=="weather"){
        bool funnel=n>=2&&(args[1]=="tornado"||args[1]=="waterspout");
        int grade=0;
        if(n<2||n>3||(!funnel&&(n!=2||(args[1]!="clear"&&args[1]!="rain"&&args[1]!="thunder")))||
           (n==3&&(!integer(args[2],grade)||grade<1||grade>5))){
            usage("/weather clear | rain | thunder | tornado [1-5] | waterspout [1-5]");return;
        }
        auto matches=[&](const WeatherFront& f){
            if(args[1]=="clear")return f.cloud<.12f;
            if(args[1]=="rain")return f.precipitation>.55f&&f.storm<.18f;
            if(args[1]=="thunder")return f.storm>.75f;
            if(f.vortex<=.67f||(grade&&f.grade!=grade))return false;
            if(args[1]=="waterspout"){
                Block surface;w.RainSurface(int(std::floor(f.centerX)),int(std::floor(f.centerZ)),surface);
                return surface==Block::Water;
            }
            return true;
        };
        for(int offset=0;offset<200000;offset+=8){
            double t=w.weatherTime+offset;
            if(matches(FrontAt(w.recipe.seed,p.x,p.z,t,w.SeasonPhase()))&&matches(FrontAt(w.recipe.seed,p.x,p.z,t+12,w.SeasonPhase()))){
                w.ChangeWeather(t);e.reply="Local weather";e.detail=args[1];return;
            }
        }
        e.reply="No matching front nearby.";return;
    }
    if(cmd=="tp"||cmd=="teleport"){
        float x=0,y=0,z=0;
        if(n!=4||!coordinate(args[1],p.x,x)||!coordinate(args[2],p.y,y)||!coordinate(args[3],p.z,z)||
           std::abs(x)>=8388500||std::abs(z)>=8388500||y<w.FloorY()||!atmosphere::validAltitude(y)){
            usage("/tp x y z  ·  /tp ~ ~5 ~");return;
        }
        p.x=x;p.y=y;p.z=z;p.driftVelocity={};e.reply="Teleported";return;
    }
    if(cmd=="clear"){
        if(n!=1&&(n!=2||args[1]!="@s")){usage("/clear [@s]");return;}
        int64_t removed=0;
        for(int i=0;i<AllSlots;++i){
            removed+=p.Slot(i).amount;
            p.Slot(i)={};
        }
        p.craftRemaining=0;
        e.reply="Items cleared";e.detail=std::to_string(removed);return;
    }
    if(cmd=="give"){
        auto begin=n>1&&args[1]=="@s"?2u:1u;
        int amount=1;
        if((n!=begin+1&&n!=begin+2)||(n==begin+2&&!integer(args.back(),amount))||amount<1||amount>2304){
            usage("/give [@s] item_id [1..2304]");return;
        }
        int id=-1;const auto& name=args[begin];
        if(!integer(name,id)){
            for(int i=1;i<=int(LastItem);++i)
                if(KnownItem(i)&&key(BlockName(Block(i)))==name){id=Block(i)==WaterBucket(1)?int(WaterBucket(Full)):i;break;}
        }
        if(id<=0||!KnownItem(id)||Block(id)==Block::Shrine){e.reply="Unknown item.";return;}
        auto item=InventoryItem(Block(id));
        int remaining=amount-p.Store(item,amount);
        e.reply=remaining?"Inventory full":"Item received";
        e.detail=std::to_string(amount-remaining)+" × "+BlockName(item);return;
    }
    if(cmd=="seed"&&n==1){e.reply="World seed";e.detail=std::to_string(w.recipe.seed);return;}
    if(cmd=="where"&&n==1){
        e.reply="Coordinates";
        e.detail=std::to_string(int(std::floor(p.x)))+"  "+std::to_string(int(std::floor(p.y)))+"  "+std::to_string(int(std::floor(p.z)));return;
    }
    if(cmd=="heal"&&n==1){p.health=100;p.air=15;e.reply="Health restored.";return;}
    e.reply="Unknown command. Type /help.";
}
}
void VoxelWorld::SubmitChat(std::string author,std::string input){
    auto first=input.find_first_not_of(' ');
    if(first==input.npos||input.size()>1024||author.size()>128)return;
    ChatEntry entry{std::move(author),input.substr(first,input.find_last_not_of(' ')-first+1),{},{}};
    if(entry.input.front()=='/')execute(*this,entry);
    if(chat.size()==ChatLimit)chat.erase(chat.begin());
    chat.push_back(std::move(entry));
}
}
