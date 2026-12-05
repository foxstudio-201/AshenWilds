#pragma once
#include <memory>
class TitleScreen;

class DiscordPresence {
public:
    static bool Available();
    void Update(const TitleScreen& screen,bool enabled);
    void Stop();
private:
    struct Session;
    std::shared_ptr<Session> session_;
};
