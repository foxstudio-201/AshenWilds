#include "core/ModRegistry.h"
#include "core/PerformanceStats.h"
#include "render/TitleScene.h"
#include "ui/TitleScreen.h"
#include "rlgl.h"
#include "core/DiscordPresence.h"
#ifdef _WIN32
#include "windows/GameWindowIcon.h"
#endif

#include <filesystem>
#include <exception>
#include <fstream>
#include <cstdlib>
#include <cstdio>
#include <string_view>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

static fs::path LauncherDataDirectory() {
#ifdef _WIN32
    wchar_t* value=nullptr;
    size_t size=0;
    _wdupenv_s(&value,&size,L"ASHEN_DATA_DIR");
    fs::path result=value?fs::path(value):fs::path{};
    std::free(value);
    if(result.is_absolute()) return result;
#endif
    return {};
}

static fs::path ProfileDirectory() {
#ifdef _WIN32
    wchar_t* value=nullptr;
    size_t size=0;
    _wdupenv_s(&value,&size,L"LOCALAPPDATA");
    fs::path dir=value && *value ? fs::path(value) : fs::path(GetApplicationDirectory());
    std::free(value);
    return dir/"AshenWilds";
#else
    if(const char* home=std::getenv("HOME")) return fs::path(home)/".ashenwilds";
    return GetApplicationDirectory();
#endif
}

// The test fixture uses the keyboard and pointer subset of raylib's text replay format.
static bool ReadReplay(const fs::path& path, std::vector<AutomationEvent>& events,bool timed) {
    std::ifstream stream(path);
    std::string line;
    unsigned declared = 0;
    while (std::getline(stream, line)) {
        std::istringstream fields(line);
        char kind;
        if (!(fields >> kind) || kind == '#') continue;
        if (kind == 'c') {
            if (!(fields >> declared) || declared > 10000) return false;
            continue;
        }
        AutomationEvent e{};
        if (kind != 'e' || !(fields >> e.frame >> e.type >> e.params[0] >> e.params[1] >> e.params[2] >> e.params[3]))
            return false;
        const bool validKey = (e.type==1 || e.type==2) && e.params[0]>=0 && e.params[0]<=KEY_KB_MENU;
        const bool validPointer = (e.type==7 && e.params[0]>=0 && e.params[1]>=0) ||
                                  (e.type==8 && e.params[0]>=-120 && e.params[0]<=120 && e.params[1]>=-120 && e.params[1]<=120) ||
                                  ((e.type==5 || e.type==6) && (e.params[0]==MOUSE_BUTTON_LEFT || e.params[0]==MOUSE_BUTTON_RIGHT));
        const bool padId=e.params[0]>=0 && e.params[0]<4;
        const bool validPad=padId && (e.type==9 || e.type==10 || ((e.type==11 || e.type==12) &&
            e.params[1]>=1 && e.params[1]<=GAMEPAD_BUTTON_RIGHT_THUMB) || (e.type==13 && e.params[1]>=0 &&
            e.params[1]<=GAMEPAD_AXIS_RIGHT_TRIGGER && e.params[2]>=-32768 && e.params[2]<=32767));
        const bool validText=e.type==100 && e.params[0]>=32 && e.params[0]<=0x10ffff;
        const bool validProbe=timed&&(e.type==101||e.type==102||e.type==104||(e.type==103&&e.params[0]>=2&&e.params[0]<=4096));
        if ((!validKey && !validPointer && !validPad && !validText && !validProbe) ||
            events.size() >= 10000 || e.frame > 36000 || (!events.empty() && e.frame < events.back().frame)) return false;
        events.push_back(e);
    }
    return !events.empty() && declared == events.size();
}

static int RunGame(int argc, char** argv) {
    const auto heldCatalog=argc==3 && std::string_view(argv[1])=="--export-held-catalog"
        ?fs::absolute(argv[2]):fs::path{};
    bool settleBeforeFlight=argc==4 && std::string_view(argv[1])=="--settled-time-replay";
    const bool timeReplay=settleBeforeFlight||(argc==4 && std::string_view(argv[1])=="--time-replay");
    const bool resumeReplay=timeReplay || (argc==4 && std::string_view(argv[1])=="--resume-replay");
    const bool replay = resumeReplay || (argc == 4 && std::string_view(argv[1]) == "--replay");
    const fs::path launcherData=replay?fs::path{}:LauncherDataDirectory();
    if(!launcherData.empty()) {
        fs::create_directories(launcherData);
        std::setvbuf(stdout,nullptr,_IONBF,0);
    }
    const fs::path input = replay ? fs::absolute(argv[2]) : fs::path{};
    const fs::path captures = replay ? fs::absolute(argv[3]) : fs::path{};
    std::error_code error;
    // Launcher starts the process with its Unicode installation directory as cwd.
    if(launcherData.empty()) fs::current_path(GetApplicationDirectory(), error);
    if (error) return 1;
    if (replay) {
        fs::create_directories(captures, error);
        if (error || !fs::is_regular_file(input)) return 2;
    }

    unsigned flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT;
    if (replay || !heldCatalog.empty()) flags |= FLAG_WINDOW_HIDDEN | FLAG_WINDOW_ALWAYS_RUN;
    SetConfigFlags(flags);
#ifdef _WIN32
    IdentifyGameProcess();
#endif
    InitWindow(1280, 720, "The Ashen Wilds");
    if (!IsWindowReady()) return 3;
    SetWindowMinSize(800, 540);
#ifdef _WIN32
    ApplyGameWindowIcon(GetWindowHandle());
#else
    Image icon=LoadImage("assets/branding/AshenWilds.png");
    if(IsImageValid(icon)){SetWindowIcon(icon);UnloadImage(icon);}
#endif
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    ModRegistry mods;
    if(!heldCatalog.empty()){
        auto scene=std::make_unique<TitleScene>();
        scene->Initialize(GetScreenWidth(),GetScreenHeight(),mods);
        auto realm=std::make_unique<wilds::RealmView>();
        realm->Initialize(scene->LeafBlock(),scene->Plants(),scene->TreeParts(),scene->Torches(),scene->Cacti(),scene->Desert(),heldCatalog);
        realm->Release();scene->Shutdown();CloseWindow();
        return 0;
    }
    const auto profileDirectory=replay?captures:launcherData.empty()?ProfileDirectory():launcherData;
    mods.Scan(launcherData.empty()?fs::path("mods"):launcherData/"mods",profileDirectory);
    GraphicsSettings graphics;
    const fs::path prefs = launcherData/"graphics.cfg";
    if(!replay||resumeReplay){
        std::ifstream file(replay ? captures/prefs : prefs);
        graphics.Load(file);
    }
    if(replay)TraceLog(LOG_INFO,"REPLAY: bloom %d, shadows %d, render scale %d",graphics.bloom,graphics.shadows,graphics.renderScale);
    graphics.ApplyDisplay();
    TitleScene scene;
    try {
        scene.Initialize(GetScreenWidth(), GetScreenHeight(), mods);
    } catch(const std::exception& failure) {
        TraceLog(LOG_ERROR,"Cannot initialize title scene: %s",failure.what());
        CloseWindow();
        return 4;
    }
    TitleScreen title(scene, graphics);
    graphics.viewDistance=std::min(graphics.viewDistance,scene.Hardware().MaxViewChunks());
    if(timeReplay)TraceLog(LOG_INFO,"REPLAY: view distance %d chunks, window %dx%d",graphics.viewDistance,GetScreenWidth(),GetScreenHeight());
    title.Initialize(profileDirectory/"character.name",replay?captures/prefs:prefs,!replay || resumeReplay);
    DiscordPresence presence;
    std::vector<AutomationEvent> events;
    PerformanceStats stats;
    unsigned int frame = 0, event = 0, shots = 0;
    struct FrameSample {unsigned frame;double update,render,map,interval;};
    std::vector<FrameSample> samples;
    double lastFrameEnd=GetTime();
    double realtimeOrigin=0;
    bool realtimeProbe=false;
    bool failed = replay && (!ReadReplay(input,events,timeReplay) || !scene.HasImportedPlayer());
    while (!failed && !WindowShouldClose() && !title.ShouldQuit()) {
        bool readingSave=replay&&title.ReadingWorld();
        bool waitingForTerrain=false;
        if(settleBeforeFlight&&event<events.size()&&events[event].frame==frame&&(events[event].type==104||(events[event].type==2&&events[event].params[0]==KEY_W))){
            if(title.TerrainSettled()){
                TraceLog(LOG_INFO,"TERRAIN: initial streaming queue drained before flight");
                settleBeforeFlight=false;
            }else{readingSave=true;waitingForTerrain=true;}
        }
        while (!readingSave && event < events.size() && events[event].frame == frame) {
            const auto& inputEvent=events[event++];
            if(inputEvent.type==100)title.InputCharacter(inputEvent.params[0]);
            else if(timeReplay&&inputEvent.type==101){
                title.ReplayTurnAround();
                TraceLog(LOG_INFO,"TERRAIN TURN: %.4f",GetTime());
            }else if(timeReplay&&inputEvent.type==102)title.TraceTerrainCoverage();
            else if(timeReplay&&inputEvent.type==103)graphics.viewDistance=std::min(inputEvent.params[0],scene.Hardware().MaxViewChunks());
            else if(timeReplay&&inputEvent.type==104){
                realtimeProbe=inputEvent.params[0]==1;
                if(realtimeProbe){
                    realtimeOrigin=GetTime()-frame/60.;
                    TraceLog(LOG_INFO,"REPLAY: stationary camera using gameplay clock");
                }
            }else PlayAutomationEvent(inputEvent);
        }
        if(IsKeyPressed(KEY_F3))graphics.showFps=!graphics.showFps;
        const double frameStart=GetTime();
        // Streaming still advances while the replay waits. Keep the simulation
        // clock fixed so worker speed cannot change the weather of the benchmark.
        const float delta=waitingForTerrain?0.f:replay&&!realtimeProbe?1.f/60.f:GetFrameTime();
        title.Update(delta, mods);
        if(!replay)presence.Update(title,graphics.discordPresence!=0);
        const double afterUpdate=GetTime();
        if(graphics.showFps)stats.Sample(afterUpdate,(afterUpdate-frameStart)*1000,scene.Hardware());
        else stats.Reset();
        title.PrepareModelSlots();
        const float time=replay&&!realtimeProbe?frame/60.f:static_cast<float>(GetTime()-realtimeOrigin);
        if(graphics.showFps)stats.BeginGpu();
        title.BeginFrame(time);
        const Rectangle view=graphics.Viewport();
        BeginScissorMode(static_cast<int>(view.x),static_cast<int>(view.y),static_cast<int>(view.width),static_cast<int>(view.height));
        BeginMode2D(Camera2D{{view.x,view.y},{0,0},0,1});
        title.Draw(mods);
        if(graphics.showFps)title.DrawPerformance(stats);
        EndMode2D();
        EndScissorMode();
        if(graphics.showFps){rlDrawRenderBatchActive();stats.EndGpu();}
        if (IsKeyPressed(KEY_F9)) {
            rlDrawRenderBatchActive();
            Image pixels = LoadImageFromScreen();
            const auto dest = replay ? captures / TextFormat("frame-%02i.png", ++shots) : launcherData/"AshenWilds-capture.png";
            bool ok=false;
            if(IsImageValid(pixels)){
                int size=0;
                if(auto* png=ExportImageToMemory(pixels,".png",&size)){
                    std::ofstream shot(dest,std::ios::binary);
                    shot.write(reinterpret_cast<const char*>(png),size);
                    shot.close();ok=bool(shot);
                    MemFree(png);
                }
            }
            UnloadImage(pixels);
            failed = replay && !ok;
        }
        scene.EndFrame();
        if(timeReplay){
            const double end=GetTime();
            if(!readingSave)samples.push_back({frame,(afterUpdate-frameStart)*1000.,(end-afterUpdate)*1000.,title.MapPrepareMs(),(end-lastFrameEnd)*1000.});
            lastFrameEnd=end;
        }
        if(!readingSave)++frame;
        if (replay && event == events.size() && !title.ShouldQuit() && !WindowShouldClose()) failed = true;
    }
    if (replay) {
        if(timeReplay){
            std::ofstream timing(captures/"frame-times.csv");
            timing<<"frame,update_ms,render_present_ms,map_prepare_ms,frame_ms\n";
            for(auto s:samples)timing<<s.frame<<','<<s.update<<','<<s.render<<','<<s.map<<','<<s.interval<<'\n';
        }
        TraceLog(LOG_INFO, "REPLAY: %u frames, %u captures, %u/%u events", frame,shots,event,static_cast<unsigned>(events.size()));
        failed = failed || !shots || event != events.size();
    } else {
        std::ofstream file(prefs);
        if(!graphics.borderless) { graphics.windowWidth=GetScreenWidth(); graphics.windowHeight=GetScreenHeight(); }
        graphics.Save(file);
    }
    presence.Stop();
    stats.ReleaseGpu();
    title.Shutdown();
    scene.Shutdown();
    CloseWindow();
    return failed ? 4 : 0;
}

int main(int argc,char** argv){
    try { return RunGame(argc,argv); }
    catch(const std::exception& error){
        std::fprintf(stderr,"Ashen Wilds: %s\n",error.what());
        return 5;
    }
}
