#include "core/DiscordPresence.h"
#ifdef ASHEN_DISCORD_SOCIAL
#define DISCORDPP_IMPLEMENTATION
#include <discordpp.h>
#include "ui/TitleScreen.h"
#include <ctime>

struct DiscordPresence::Session {
    discordpp::Client client;
    std::pair<std::string,std::string> lastActivity;
    const std::time_t started=std::time(nullptr);
    double nextCheck=0,refreshAt=0;
    bool lastSuccess=false;
    Session(){client.SetApplicationId(1578668026109100072ULL);}
};
bool DiscordPresence::Available(){return true;}
void DiscordPresence::Update(const TitleScreen& screen,bool enabled){
    if(!enabled){Stop();return;}
    if(!session_)session_=std::make_shared<Session>();
    discordpp::RunCallbacks();
    auto& session=*session_;
    const double now=GetTime();
    if(now<session.nextCheck)return;
    session.nextCheck=now+5;
    const auto status=screen.DiscordStatus();
    if(status==session.lastActivity&&now<session.refreshAt)return;
    discordpp::Activity activity;
    activity.SetType(discordpp::ActivityTypes::Playing);
    activity.SetDetails(status.first);
    if(!status.second.empty())activity.SetState(status.second);
    discordpp::ActivityTimestamps timestamps;
    timestamps.SetStart(session.started);
    activity.SetTimestamps(timestamps);
    session.lastActivity=status;
    session.refreshAt=now+60;
    session.client.UpdateRichPresence(activity,[weak=std::weak_ptr<Session>(session_),status](discordpp::ClientResult result){
        auto active=weak.lock();
        if(!active||active->lastActivity!=status)return;
        const bool success=result.Successful();
        if(success&&!active->lastSuccess)TraceLog(LOG_INFO,"DISCORD: Rich Presence acknowledged");
        if(!success){
            active->refreshAt=GetTime()+15;
            if(active->lastSuccess)TraceLog(LOG_INFO,"DISCORD: desktop activity unavailable, will retry");
        }
        active->lastSuccess=success;
    });
}
void DiscordPresence::Stop(){
    if(!session_)return;
    session_->client.ClearRichPresence();
    discordpp::RunCallbacks();
    session_.reset();
}
#else
bool DiscordPresence::Available(){return false;}
void DiscordPresence::Update(const TitleScreen&,bool){}
void DiscordPresence::Stop(){}
#endif
