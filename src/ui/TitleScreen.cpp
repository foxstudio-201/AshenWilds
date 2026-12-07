#include "ui/TitleScreen.h"
#include "core/PerformanceStats.h"
#include "core/UiText.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <filesystem>
#define GLFW_INCLUDE_NONE
#include <glfw/include/GLFW/glfw3.h>

#ifdef ASHEN_DIRECT_RENDERER
extern "C" GLFWwindow* ashenCursorWindow();
#endif

namespace {
constexpr Color ivory{239,228,203,255}, bronze{214,173,115,255}, muted{181,183,176,255};
constexpr const char* mainItems[] = {"Create world", "Load world", "Character", "Mods", "Settings", "Quit game"};
constexpr int visibleMotions=8;
constexpr float gameLogoEnd=2.8f, technologyLogoEnd=5.8f, splashFade=.6f;
float smoothFade(float value){
    const float t=std::clamp(value,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
constexpr const char* expressions[]={"Neutral","Smile","Focused","Surprised","Sleepy","Blink"};
const char* Toggle(bool value) { return value ? "On" : "Off"; }
const char* ClipLabel(const std::string& name) {
    if (name == "WalkForward") return "Walk forward";
    if (name == "WalkBackward") return "Walk backward";
    if (name == "RunForward") return "Run forward";
    if (name == "Idle_LookAround") return "Look around";
    if (name == "FlyUp") return "Fly up";
    if (name == "FlyDown") return "Fly down";
    if (name == "FlyBackward") return "Fly backward";
    if (name == "SwimUp") return "Swim up";
    if (name == "SwimBack") return "Backstroke";
    if(name=="TreadWater")return "Tread water";
    if(name=="SwimSlow")return "Breaststroke";
    if(name=="SwimFast")return "Front crawl";
    if(name=="DiveDown")return "Dive down";
    if(name=="BreakBlock")return "Break block";
    if(name=="PlaceBlock")return "Place block";
    if(name=="Fly") return "Fly forward";
    if(name=="FlyIdle") return "Hover";
    if(name=="FlyLeft") return "Fly left";
    if(name=="FlyRight") return "Fly right";
    if(name=="CrouchWalk") return "Crouch walk";
    return name.c_str();
}
}
float TitleScreen::Width() const { return graphics_.Viewport().width; }
float TitleScreen::Height() const { return graphics_.Viewport().height; }
float TitleScreen::Left() const { return Width()*.06f; }

void TitleScreen::Initialize(const std::filesystem::path& profile,const std::filesystem::path& graphicsPath,bool readSaved) {
    Image sheet=LoadImage("assets/ui/cursors/tiles.png");
    if(IsImageValid(sheet)){
        cursorTiles_=LoadTextureFromImage(sheet);
        SetTextureFilter(cursorTiles_,TEXTURE_FILTER_POINT);
        constexpr int arrow=26;
        Image pointer=ImageFromImage(sheet,{float(arrow%20*16),float(arrow/20*16),16,16});
        ImageResizeNN(&pointer,32,32);
        ImageFormat(&pointer,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        GLFWimage image{pointer.width,pointer.height,static_cast<unsigned char*>(pointer.data)};
#ifdef ASHEN_DIRECT_RENDERER
        GLFWwindow* window=ashenCursorWindow();
#else
        GLFWwindow* window=glfwGetCurrentContext();
#endif
        if(window&&image.pixels){
            menuCursor_=glfwCreateCursor(&image,2,1);
            if(menuCursor_)glfwSetCursor(window,menuCursor_);
        }
        UnloadImage(pointer);
        UnloadImage(sheet);
    }
    graphicsPath_=graphicsPath;
    audio_.SetLevels(graphics_.musicVolume,graphics_.soundVolume,graphics_.environmentVolume);
    audio_.Initialize();
    profilePath_=profile;LoadPreferences(readSaved);
    std::ifstream saved(profile,std::ios::binary);
    std::string stored;
    if(readSaved && std::getline(saved,stored) && stored.size()<=97) {
        if(!stored.empty() && stored.back()=='\r') stored.pop_back();
        stored=NormalizeUiText(stored);
        page_=Page::Name;
        for(const char* c=stored.c_str();*c;) {
            int bytes=0;
            int code=GetCodepointNext(c,&bytes);
            if(code=='?' && *c!='?') {editName_.clear();break;}
            InputCharacter(code); c+=bytes;
        }
        if(editName_==stored && stored.find_first_not_of(' ')!=std::string::npos) name_=editName_;
        editName_.clear(); page_=Page::Splash;
    }
    outfitPath_=profile.parent_path()/"appearance.cfg";
    scene_.Prints().SetDirectory(profile.parent_path()/"cape-images");
    outfitSaved_=readSaved && !name_.empty() && savedLook_.Load(outfitPath_);
    libraryPath_=profile.parent_path()/"character-library.cfg";
    if(readSaved && library_.Load(libraryPath_)) {
        name_=library_.name=NormalizeUiText(library_.name);
        outfitSaved_=!library_.skins.empty();
        if(outfitSaved_) savedLook_=library_.skins[library_.active];
    } else {
        library_.name=name_;
        if(outfitSaved_) library_.skins.push_back(savedLook_);
    }
    scene_.SetAppearance(savedLook_);
    std::vector<int> letters;
    for(auto [start,end]:{std::pair{32,0x1b0},std::pair{0x2000,0x203a},std::pair{0x2190,0x2193},std::pair{0x300,0x36f},std::pair{0x1ea0,0x1ef9}})
        for(int i=start;i<=end;++i) letters.push_back(i);
    auto loadFace=[&](const char* path,int size,bool& owned) {
        auto face=LoadFontEx(path,size,letters.data(),static_cast<int>(letters.size()));
        owned=face.texture.id && face.texture.id!=GetFontDefault().texture.id;
        if(owned) {GenTextureMipmaps(&face.texture);SetTextureFilter(face.texture,TEXTURE_FILTER_TRILINEAR);}
        return owned?face:GetFontDefault();
    };
    font_=loadFace("assets/fonts/Lora.ttf",66,ownsFont_);
    nameFont_=loadFace("assets/fonts/BeVietnamPro-Medium.ttf",50,ownsNameFont_);
    constexpr const char* commandFiles[]={"00_follow","01_attack_target","02_defend_guard","03_sleep","04_sit","05_stay_stand","06_fly_free"};
    static_assert(std::size(commandFiles)==std::tuple_size_v<decltype(dragonOrderIcons_)>);
    for(size_t i=0;i<dragonOrderIcons_.size();++i){
        dragonOrderIcons_[i]=LoadTexture(TextFormat("assets/ui/dragon_commands/%s.png",commandFiles[i]));
        if(dragonOrderIcons_[i].id)SetTextureFilter(dragonOrderIcons_[i],TEXTURE_FILTER_POINT);
    }
    constexpr const char* stats[]={"01_gioi_tinh_gender","02_tuoi_age","03_sinh_truong_growth","04_tinh_trang_condition",
        "05_di_bo_walk","06_chay_run","07_bay_fly","08_dac_tinh_traits","09_trang_thai_status"};
    for(size_t i=0;i<std::size(stats);++i){
        auto& icon=dragonStatIcons_[i];icon=LoadTexture(TextFormat("assets/ui/dragon_commands/%s.png",stats[i]));
        if(icon.id)SetTextureFilter(icon,TEXTURE_FILTER_POINT);
    }
    uiWeave_=LoadTexture("assets/ui/charcoal-weave.png");
    if(uiWeave_.id) SetTextureWrap(uiWeave_,TEXTURE_WRAP_REPEAT);
    modeArt_=LoadTexture("assets/ui/world_modes.png");
    if(modeArt_.id)SetTextureFilter(modeArt_,TEXTURE_FILTER_BILINEAR);
    climateIcons_=LoadTexture("assets/ui/climate.png");
    if(climateIcons_.id)SetTextureFilter(climateIcons_,TEXTURE_FILTER_BILINEAR);
    creativeLandscape_=LoadTexture("assets/ui/creative_landscape.png");
    if(creativeLandscape_.id)SetTextureFilter(creativeLandscape_,TEXTURE_FILTER_POINT);
    seal_ = LoadTexture("assets/branding/AshenWilds.png");
    if(seal_.id){GenTextureMipmaps(&seal_);SetTextureFilter(seal_,TEXTURE_FILTER_TRILINEAR);}
    titleLogo_=LoadTexture("assets/branding/AshenWild_Title.png");
    if(titleLogo_.id){GenTextureMipmaps(&titleLogo_);SetTextureFilter(titleLogo_,TEXTURE_FILTER_TRILINEAR);}

    constexpr std::array paths{"assets/branding/ue5.png","assets/branding/Blender.png","assets/branding/NVIDIA.png"};
    for(size_t i=0;i<paths.size();++i){
        auto& logo=technologyLogos_[i];
        logo=LoadTexture(paths[i]);
        if(IsTextureValid(logo)){
            GenTextureMipmaps(&logo);
            SetTextureFilter(logo,TEXTURE_FILTER_TRILINEAR);
        }
    }
    constexpr std::array allyAccessPaths{"assets/ui/ally_access/ally_access_01.png",
                                        "assets/ui/ally_access/ally_access_02.png",
                                        "assets/ui/ally_access/ally_access_03.png"};
    for(size_t i=0;i<allyAccessBackgrounds_.size();++i){
        allyAccessBackgrounds_[i]=LoadTexture(allyAccessPaths[i]);
        if(IsTextureValid(allyAccessBackgrounds_[i])){
            GenTextureMipmaps(&allyAccessBackgrounds_[i]);
            SetTextureFilter(allyAccessBackgrounds_[i],TEXTURE_FILTER_TRILINEAR);
        }
    }
}

void TitleScreen::Label(const char* text, float x, float y, float size, Color tint, float spacing) const {
    DrawTextEx(font_, Tr(text), {x,y}, size, spacing, tint);
}
Rectangle TitleScreen::RowBounds(int index) const {
    const float h = Height();
    const float top = page_ == Page::Main ? .384f : .32f;
    const float step = page_==Page::Character ? std::min(h*.053f,48.f) :
                       std::min(h*.065f,57.f);
    const float panel = .36f;
    return {Left(), h*top + index*step, std::min(Width()*panel,h*1.01f), step-2};
}
void TitleScreen::Row(Rectangle r, const char* name, const char* value, bool selected) const {
    value=Tr(value);name=Tr(name);
    const float fontSize = std::clamp(Height()*.031f,13.f,26.f);
    if (selected) {
        DrawRectangleGradientH(static_cast<int>(r.x),static_cast<int>(r.y),static_cast<int>(r.width),static_cast<int>(r.height),
                               {91,75,54,161},{42,38,34,10});
        DrawRectangleRec({r.x,r.y+r.height*.20f,2,r.height*.60f},bronze);
    }
    Label(name,r.x+16,r.y+(r.height-fontSize)*.5f,fontSize,selected ? ivory : muted);
    if (*value) {
        const auto size=MeasureTextEx(font_,value,fontSize*.78f,1);
        Label(value,r.x+r.width-size.x-12,r.y+(r.height-fontSize*.78f)*.5f,fontSize*.78f,bronze);
    }
}
std::vector<TitleScreen::Option> TitleScreen::GraphicsOptions(int group,int section) const {
    using G=GraphicsSettings;
    const auto value=[this](const char* label,int G::*field, std::initializer_list<const char*> choices) -> Option {
        if(!scene_.CanSampleDepth() && (field==&GraphicsSettings::bounce || field==&GraphicsSettings::contactShading ||
            field==&GraphicsSettings::rays || field==&GraphicsSettings::aoRadius)) return {label,"Depth unavailable"};
        return {label,choices.begin()[graphics_.*field],Action::Value,field,static_cast<int>(choices.size())};
    };
    const auto switcher=[&](const char* label,int G::*field){ return value(label,field,{"Off","On"}); };
    if(group==0 && section==0) {
        const int fps=G::FrameCaps[graphics_.frameCap];
        return {{"Window mode",graphics_.borderless ? "Borderless" : "Windowed",Action::Window},
                {"Window size",TextFormat("%d x %d",GetScreenWidth(),GetScreenHeight()),graphics_.borderless ? Action::Info : Action::WindowSize},
                value("Aspect ratio",&G::aspect,{"Auto","16:9","16:10","21:9","4:3"}),
                {"Frame rate limit",fps ? std::to_string(fps)+" FPS" : "Unlimited",Action::FrameCap},
                {"Vertical sync",Toggle(graphics_.vsync),Action::Vsync},
                switcher("Performance overlay (F3)",&G::showFps)};
    }
    if(group==0) return {switcher("Camera drift",&G::cameraMotion),switcher("Follow cursor",&G::cursorLook),value("First-person view",&G::bodyView,{"Hand and item","Full body"})};
    if(group==1 && section==0) {
        static constexpr const char* names[]={"Low","Medium","High","Ultra","Custom"};
        return {{"Graphics preset",names[graphics_.Preset()],Action::Preset},
                value("Texture quality",&G::textures,{"Low (original)","Medium","High","Ultra"}),
                graphics_.dlss&&scene_.Hardware().Dlss()?Option{"Render scale","Controlled by DLSS"}:value("Render scale",&G::renderScale,{"60%","80%","100%","125%","150%"})};
    }
    if(group==1 && section==1) return {
        value("Shadow maps",&G::shadows,{"Off","512 px","1024 px","2048 px"}),
        value("Indirect light (SSGI)",&G::bounce,{"Off","Low","High","Ultra"}),
        switcher("Contact shadows (SSAO)",&G::contactShading),switcher("Atmospheric fog",&G::fog),
        value("Clouds",&G::clouds,{"Off","Classic clouds","Volumetric clouds"}),
        switcher("Volumetric cloud shadows",&G::cloudShadows),
        value("Cloud shadow quality",&G::cloudShadowQuality,{"Low","Medium","High"})};
    if(group==1) return {value("Bloom",&G::bloom,{"Off","Subtle","Standard","Strong"}),
                        value("Light shafts (god rays)",&G::rays,{"Off","Low","High","Ultra"}),
                        value("Exposure",&G::exposure,{"Low","Standard","High"})};
    if(section==0) return {switcher("Edge smoothing",&G::antialias),
                        value("Image sharpness",&G::sharpness,{"Off","25%","50%","75%","100%"})};
    if(section==1) return {value("Texture filtering",&G::textureFilter,{"Pixel art","Nearest","Bilinear","Trilinear"}),
                        value("Shadow filtering",&G::shadowFilter,{"Hard","PCF 3 x 3","PCF 5 x 5"}),
                        value("Occlusion radius",&G::aoRadius,{"Near","Standard","Wide"})};
#ifdef ASHEN_DIRECT_RENDERER
    constexpr const char* renderer="Direct3D";
#else
    constexpr const char* renderer="OpenGL";
#endif
    auto unavailable=[](const char* label){
        Option row{label,"Unavailable"};
        row.disabled=true;
        return row;
    };
    return {{"Renderer",renderer},{"Graphics card",scene_.Hardware().AdapterName()},
            scene_.Hardware().Dlss()?value("NVIDIA DLSS",&G::dlss,{"Off","Quality","Balanced","Performance"}):unavailable("NVIDIA DLSS"),
            scene_.Hardware().Rays()?switcher("Ray-traced contact shadows",&G::rayShadows):unavailable("Ray-traced contact shadows")};
}
void TitleScreen::Change(const Option& option,int dir) {
    if(option.disabled)return;
    const auto cycle=[dir](int current,int count){return (current+dir+count)%count;};
    switch(option.action) {
        case Action::Value: graphics_.*option.member=cycle(graphics_.*option.member,option.count); break;
        case Action::Preset: {
            int current=graphics_.Preset();
            graphics_.SetPreset(current==4 ? (dir>0?0:3) : cycle(current,4));
            break;
        }
        case Action::WindowSize: {
            const auto widths=graphics_.WindowWidths();
            auto it=std::find(widths.begin(),widths.end(),GetScreenWidth());
            int i=it==widths.end() ? 0 : cycle(static_cast<int>(it-widths.begin()),static_cast<int>(widths.size()));
            graphics_.windowWidth=widths[i];
            graphics_.windowHeight=widths[i]*9/16;
            graphics_.ApplyDisplay();
            break;
        }
        case Action::Window:
            if(!graphics_.borderless) { graphics_.windowWidth=GetScreenWidth(); graphics_.windowHeight=GetScreenHeight(); }
            graphics_.borderless=!graphics_.borderless; graphics_.ApplyDisplay(); break;
        case Action::FrameCap: graphics_.frameCap=cycle(graphics_.frameCap,static_cast<int>(GraphicsSettings::FrameCaps.size()));
            SetTargetFPS(GraphicsSettings::FrameCaps[graphics_.frameCap]); break;
        case Action::Vsync: graphics_.vsync=!graphics_.vsync;
            if(graphics_.vsync) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT); break;
        default: break;
    }
    if(option.action!=Action::Info) TraceLog(LOG_INFO,"SETTINGS: changed %s",option.label);
}
int TitleScreen::CharacterCount() const {
    return characterTab_ ? static_cast<int>(std::size(expressions))+1 : static_cast<int>(scene_.Clips().size())+1;
}
Rectangle TitleScreen::CharacterTabBounds(int i) const {
    const float width=RowBounds(0).width*.5f;
    return {Left()+width*i,Height()*.23f,width-4,Height()*.061f};
}
void TitleScreen::CharacterTab(int index) {
    characterTab_=index;
    selected_=index ? expression_ : currentClip_;
    firstRow_=std::max(0,selected_-visibleMotions+1);
}
std::pair<std::string,std::string> TitleScreen::DiscordStatus() const {
    const char* activity="At the main menu";
    const char* mode="";
    if(realm_ && (page_==Page::Playing||page_==Page::Map||page_==Page::Inventory||page_==Page::Pause||
                  page_==Page::Arrival||page_==Page::Dying||page_==Page::Settings)){
        mode=realm_->recipe.mode==wilds::Mode::Survival?"Survival":realm_->recipe.mode==wilds::Mode::Creative?"Creative":"Adventure";
        activity=realm_->mountedDragon?"Riding a dragon":InOrbitalChart()?"Exploring space":"Exploring the world";
    }
    switch(page_){
    case Page::Name:case Page::Dressing:case Page::Profile:case Page::Character:activity="Customizing a character";break;
    case Page::Modes:case Page::Setup:case Page::Load:activity="Choosing a world";break;
    case Page::WorldLoading:activity="Loading a world";break;
    case Page::Map:activity="World map";break;
    case Page::Inventory:activity=realm_&&realm_->player.station?"At a workshop":"Inventory";break;
    case Page::Pause:activity="Paused";break;
    case Page::Settings:activity="Settings";break;
    case Page::Mods:activity="Mods";break;
    default:break;
    }
    return {Tr(activity),Tr(mode)};
}
void TitleScreen::Enter(Page page) {
    if(page==Page::Map){mapDragging_=false;mapRoster_=true;}
    brightnessOpen_=false;sliderGrab_=-1;bindingCapture_=-1;settingsScroll_=0;settingsGrab_=-1;
    if (page_ == Page::Main) lastMain_ = selected_;
    scene_.ShowPlayer(page!=Page::Name && page!=Page::Splash);
    scene_.SetFitting(page==Page::Dressing || page==Page::Profile);
    if(page_==Page::WorldLoading&&page!=page_&&PlaysOrigin())audio_.EndOrigin();
    if(page_==Page::Load&&page!=Page::Load)ClearGallery();
    if(page==Page::Modes){modeAge_=0;hoveredMode_=-1;}
    if(page==Page::Setup)createFade_=-1;
    if(page==Page::Pause||page==Page::Arrival)previewPending_=true;
    page_=page; selected_=page==Page::Main ? lastMain_ : 0; fade_=0;
}
void TitleScreen::Back() {
    if(page_==Page::Settings&&realm_){worldFocus_=1;Enter(Page::Pause);return;}
    if (page_ == Page::Character) {
        const auto& clips = scene_.Clips();
        const auto idle = std::find(clips.begin(), clips.end(), "Idle");
        currentClip_ = idle == clips.end() ? 0 : static_cast<int>(idle - clips.begin());
        scene_.SelectClip(currentClip_);
    }
    Enter(Page::Main);
}
void TitleScreen::Activate() {
    if (page_ == Page::Main) {
        switch(selected_) {
            case 0: case 1: OpenRealms(selected_==1); break;
            case 2: {
                Enter(Page::Character);
                const auto& clips=scene_.Clips();
                auto idle=std::find(clips.begin(),clips.end(),"Idle");
                currentClip_=idle==clips.end()?0:static_cast<int>(idle-clips.begin());
                CharacterTab(0); break;
            }
            case 3: Enter(Page::Mods); break;
            case 4: Enter(Page::Settings); break;
            case 5: shouldQuit_=true; break;
        }
    } else if (page_ == Page::Character && selected_ < CharacterCount()-1) {
        if(characterTab_==0) { currentClip_=selected_; scene_.SelectClip(currentClip_); }
        else if(selected_==5) scene_.Blink();
        else { expression_=selected_; scene_.SetExpression(expression_); }
    } else Back();
}
void TitleScreen::Update(float delta, ModRegistry& mods) {
    constexpr float slideSeconds=5.f;
    if(page_==Page::Main)
        allyAccessTime_=std::fmod(allyAccessTime_+delta,slideSeconds*(1+allyAccessBackgrounds_.size()));
    FinishSkinImport(mods);
    controls_.Poll();
    bool playing=page_==Page::Playing;
    const bool guiOwnsInput=!playing||chatOpen_||dragonWheel_;
    for(int i=0;i<2;++i){
        auto action=i==0?Controls::Break:Controls::Place;
        guiHeldAction_[i]=controls_.GameInput(action,true)&&(guiOwnsInput||guiHeldAction_[i]);
    }
    bool overlay=realm_&&(page_==Page::Inventory||page_==Page::Map||page_==Page::Pause||page_==Page::Settings);
    if(overlay){WalkRealm(delta);if(page_==Page::Dying)return;}
    bool submerged=false;
    if(playing||overlay){
        const auto eye=realmView_.Camera(realm_->player).position;
        submerged=wilds::PlayerMotion::Underwater(*realm_,eye.x,eye.y,eye.z);
    }
    const auto& weather=realmView_.Weather();
    float kilnVolume=0;Vector3 kilnPoint{};
    if(playing||overlay){
        const auto& p=realm_->player;
        for(auto& [k,g]:realm_->Workbenches())if(g->kiln&&g->remaining>0){
            auto a=g->anchor;float dx=a.x+.5f-p.x,dy=a.y+.5f-(p.y+p.Eye()),dz=a.z+.5f-p.z;
            float gain=1.f-std::sqrt(dx*dx+dy*dy+dz*dz)/10.f;
            if(gain>kilnVolume){kilnVolume=gain;kilnPoint={a.x+.5f,a.y+.55f,a.z+.5f};}
        }
    }
    audio_.SetLevels(graphics_.musicVolume,graphics_.soundVolume,graphics_.environmentVolume);
    audio_.Update(delta,(playing||overlay)?realm_.get():nullptr,submerged,weather.environmentExposure,weather.rainAudio,weather.galeAudio,weather.vortexAudio,kilnVolume,kilnPoint);
    if(!playing&&(Pressed(KEY_ENTER)||Pressed(KEY_ESCAPE)||Pressed(KEY_TAB)||Pressed(KEY_DOWN)||Pressed(KEY_UP)))audio_.Play(GameAudio::UI,.52f);
    elapsed_+=page_==Page::Splash?std::min(delta,.1f):delta;
    fade_=std::min(1.f,fade_+delta*3.5f);
    splashReveal_=std::max(0.f,splashReveal_-delta);
    const bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (page_ == Page::Splash) {
        const bool skip=click || Pressed(KEY_ENTER) || Pressed(KEY_SPACE);
        if (elapsed_>=technologyLogoEnd || skip) {
            if(click)audio_.Play(GameAudio::UI,.52f);
            splashReveal_=skip?0.f:splashFade;
            if(name_.empty()) OpenName();
            else if(scene_.CanDress() && !outfitSaved_) OpenDressing(Page::Main,true);
            else Enter(Page::Main);
        }
        return;
    }
    const Rectangle view=graphics_.Viewport();
    const Vector2 raw=GetMousePosition(), mouse{raw.x-view.x,raw.y-view.y}, motion=GetMouseDelta();
    if(click) {
        auto hit=[&](Rectangle r){return CheckCollisionPointRec(mouse,r);};
        bool control=hit(BackButton());
        if(page_==Page::Main) {
            control=control||hit(AvatarBounds());
            for(int i=0;i<int(std::size(mainItems));++i)control=control||hit(RowBounds(i));
        } else if(page_==Page::Name) {
            control=control||hit(NameButton())||hit({NameButton().x,Height()*.39f,NameButton().width,Height()*.071f});
            for(int i=0;i<2;++i)control=control||hit(GenderButton(i));
        } else if(page_==Page::Dressing) {
            for(int i=0;i<5;++i)control=control||hit(DressButton(i));
            for(int i=0;i<3;++i)control=control||hit(DressingTab(i));
            static constexpr Part featureParts[]{Part::Hair,Part::Face,Part::Eyes,Part::Nose,Part::Ears,Part::Mouth,Part::Brows};
            static constexpr Part clothesParts[]{Part::Shirt,Part::Trousers,Part::Boots};
            static constexpr Part accessoryParts[]{Part::Glasses,Part::Cape};
            const Part* parts=dressTab_==0?featureParts:dressTab_==1?clothesParts:accessoryParts;
            const int partCount=dressTab_==0?7:dressTab_==1?3:2;
            for(int i=0;i<partCount;++i)control=control||hit(PartTab(i));
            const Part focused=parts[std::clamp(dressPart_,0,partCount-1)];
            if(editor_==Editor::None && focused==Part::Shirt && draftLook_.female)
                control=control||hit(ChestSlider(0))||hit(ChestSlider(1));
            for(int i=0;i<std::min(6,int(OptionsFor(focused).styles.size()));++i)control=control||hit(StyleSlot(i));
            for(int i=0;i<int(PaletteFor(focused).size());++i)control=control||hit(DyeSwatch(i));
            control=control||hit(EditorBox(0,.784f,.49f,.046f))||hit(EditorBox(.51f,.784f,.49f,.046f));
        } else if(page_==Page::Profile) {
            if(editingDetails_) {
                control=hit(ProfileEntry(0))||hit(ProfileEntry(1))||hit(ProfileGenderButton(0))||hit(ProfileGenderButton(1))||
                    hit(ProfileBox(0,.779f,.35f,.063f))||hit(ProfileBox(.38f,.779f,.62f,.063f));
            } else {
                control=control||hit(ProfileBox(.68f,.172f,.32f,.052f));
                if(scene_.CanDress()) {
                    control=control||hit(ProfileBox(0,.832f,.53f,.064f))||(!library_.skins.empty() && hit(ProfileBox(.56f,.832f,.44f,.064f)));
                    for(int i=0;i<std::min(6,int(library_.skins.size())-galleryPage_*6);++i) {
                        auto slot=SkinSlot(i);slot.height+=Height()*.028f;
                        control=control||hit(slot);
                    }
                    if(library_.skins.size()>6) control=control||hit(ProfileBox(.89f,.326f,.105f,.045f))||hit(ProfileBox(.68f,.326f,.105f,.045f));
                }
            }
        } else if(page_==Page::Character) {
            for(int i=0;i<2;++i)control=control||hit(CharacterTabBounds(i));
            for(int i=0;i<std::min(visibleMotions,std::max(0,CharacterCount()-1-firstRow_));++i)control=control||hit(RowBounds(i));
        } else if(page_==Page::Modes) {
            for(int i=0;i<3;++i)control=control||hit(ModeCard(i));
        } else if(page_==Page::Setup) {
            for(auto r:{RealmBox(.415f,.24f,.49f,.075f),RealmBox(.415f,.34f,.49f,.067f),RealmBox(.415f,.73f,.49f,.078f)})control=control||hit(r);
            if(advanced_)for(auto r:{RealmBox(.415f,.442f,.49f,.070f),RealmBox(.415f,.53f,.49f,.067f),RealmBox(.415f,.611f,.49f,.067f)})control=control||hit(r);
        } else if(page_==Page::Load) {
            control=control||hit(RealmBox(.066f,.867f,.055f,.065f))||hit(RealmBox(.134f,.867f,.055f,.065f));
            for(int i=0;i<std::min(6,int(worlds_.size())-worldOffset_);++i){auto card=WorldCard(i);control=control||hit(card)||hit(TrashButton(card));}
            if(confirmDelete_)control=control||hit(RealmBox(.32f,.56f,.16f,.07f))||hit(RealmBox(.52f,.56f,.16f,.07f));
        } else if(page_==Page::Inventory) {
            control=false;
        } else if(page_==Page::Pause) {
            for(auto r:{RealmBox(.35f,.375f,.30f,.075f),RealmBox(.35f,.48f,.30f,.075f),RealmBox(.35f,.585f,.30f,.075f)})control=control||hit(r);
        }
        if(control)audio_.Play(GameAudio::UI,.52f);
    }
    if(OnRealmPage()){UpdateRealm(delta,click,mouse);return;}
    if(page_==Page::Dressing) {UpdateDressing(click,mouse);return;}
    if(page_==Page::Profile) {UpdateProfile(click,mouse);return;}
    if(page_==Page::Character && scene_.CanDress() && (Pressed(KEY_E) ||
       (click && CheckCollisionPointRec(mouse,{Left(),Height()*.824f,RowBounds(0).width,Height()*.060f})))) {
        OpenDressing(Page::Character,false);return;
    }
    if(page_==Page::Name) {UpdateName(click,mouse); return;}
    if(page_==Page::Mods){UpdateMods(mods,click,mouse);return;}
    if(page_==Page::Settings){UpdatePreferences(click,mouse);return;}
    if(page_==Page::Main) {
        if(Pressed(KEY_P) || (click && CheckCollisionPointRec(mouse,AvatarBounds()))) {OpenProfile();return;}
        if(Pressed(KEY_F2)) {OpenName();return;}
    } else if(click && CheckCollisionPointRec(mouse,BackButton())) {Back();return;}
    if(Pressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) {if(page_!=Page::Main) Back();return;}
    if(page_==Page::Character) {
        if(Pressed(KEY_TAB) || Pressed(KEY_RIGHT) || Pressed(KEY_LEFT)) CharacterTab(1-characterTab_);
        for(int i=0;click && i<2;++i) if(CheckCollisionPointRec(mouse,CharacterTabBounds(i))) {CharacterTab(i);return;}
        float wheel=GetMouseWheelMove();
        if(wheel!=0) selected_=std::clamp(selected_+(wheel>0?-1:1),0,CharacterCount()-1);
    }
    int count=1;
    if (page_==Page::Main) count=static_cast<int>(std::size(mainItems));
    if (page_==Page::Character) count=CharacterCount();
    if (Pressed(KEY_UP)) selected_=(selected_+count-1)%count;
    if (Pressed(KEY_DOWN)) selected_=(selected_+1)%count;
    const bool character=page_==Page::Character;
    if(character) {
        int lastItem=std::max(0,std::min(selected_,count-2));
        firstRow_=std::clamp(firstRow_,std::max(0,lastItem-visibleMotions+1),lastItem);
    }
    if (motion.x || motion.y || click) for(int i=0,n=page_==Page::Main?count:count-1;i<(character?std::min(visibleMotions,n-firstRow_):n);++i) {
        if(CheckCollisionPointRec(mouse,RowBounds(i))) {selected_=character ? i+firstRow_ : i; if(click) {Activate(); return;} break;}
    }
    if(Pressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) Activate();
}
void TitleScreen::BeginFrame(float time){
    if(page_==Page::Splash){
        BeginDrawing();
        ClearBackground(BLACK);
    }else if(!BeginRealmFrame(time)){
        const Texture2D backdrop=IsTextureValid(allyAccessBackgrounds_[1])?allyAccessBackgrounds_[1]:creativeLandscape_;
        scene_.BeginFrame(time,graphics_,backdrop);
    }
}
void TitleScreen::Draw(const ModRegistry& mods) {
    DrawPage(mods);
    if(splashReveal_>0)DrawRectangle(0,0,int(Width()),int(Height()),Fade(BLACK,smoothFade(splashReveal_/splashFade)));
}
void TitleScreen::DrawGameTitle(Rectangle box) const {
    if(!titleLogo_.id)return;
    const float scale=std::min(box.width/titleLogo_.width,box.height/titleLogo_.height);
    const float height=titleLogo_.height*scale;
    DrawTexturePro(titleLogo_,{0,0,float(titleLogo_.width),float(titleLogo_.height)},
                   {box.x,box.y+(box.height-height)*.5f,titleLogo_.width*scale,height},{},0,WHITE);
}
void TitleScreen::DrawPage(const ModRegistry& mods) {
    if(OnRealmPage()){DrawRealmUI();return;}
    const int w=static_cast<int>(Width()), h=static_cast<int>(Height());
    const float left=Left();
    if(page_==Page::Splash) {
        if(elapsed_>=gameLogoEnd){
            const float opacity=smoothFade(std::min(elapsed_-gameLogoEnd,technologyLogoEnd-elapsed_)/splashFade);
            const float scale=std::min(w/1280.f,h/720.f);
            constexpr float widths[]{150,220,232};
            constexpr float gap=84;
            float x=(w-(widths[0]+widths[1]+widths[2]+2*gap)*scale)*.5f;
            for(size_t i=0;i<technologyLogos_.size();++i){
                const auto logo=technologyLogos_[i];
                const float width=widths[i]*scale;
                if(IsTextureValid(logo)){
                    const float height=width*logo.height/logo.width;
                    DrawTexturePro(logo,{0,0,float(logo.width),float(logo.height)},{x,(h-height)*.5f,width,height},{},0,Fade(WHITE,opacity));
                }
                x+=width+gap*scale;
            }
            return;
        }
        const float opacity=smoothFade(std::min(elapsed_,gameLogoEnd-elapsed_)/splashFade);
        DrawRectangle(0,0,w,h,Fade({18,22,24,255},opacity));
        const float size=h*.19f;
        DrawTexturePro(seal_,{0,0,float(seal_.width),float(seal_.height)},{(w-size)*.5f,h*.32f,size,size},{},0,Fade(WHITE,opacity));
        const char* studio="E M B E R F A L L";
        const float fontSize=h*.043f;
        const auto dim=MeasureTextEx(font_,studio,fontSize,2);
        Label(studio,(w-dim.x)*.5f,h*.56f,fontSize,Fade(ivory,opacity),2);
        return;
    }
    if(page_==Page::Name) {DrawName(); return;}
    if(page_==Page::Dressing) {DrawDressing();return;}
    if(page_==Page::Profile) {DrawProfile();return;}
    auto drawMenuFade=[&]{
        if(fade_<1) DrawRectangle(0,0,w,h,Fade(BLACK,(1-fade_)*.75f));
    };
    if(page_==Page::Settings){
        DrawPreferences();
        drawMenuFade();
        return;
    }
    const bool main=page_==Page::Main;
    DrawRectangleGradientH(0,0,static_cast<int>(w*(main?.69f:.79f)),h,{11,18,22,250},{11,18,22,0});
    if (!main) DrawRectangleGradientH(0,0,static_cast<int>(w*.70f),h,{10,16,19,165},{10,16,19,0});
    if (main) {
        DrawGameTitle({left,h*.061f,w*.40f,h*.275f});
        for(int i=0;i<static_cast<int>(std::size(mainItems));++i) Row(RowBounds(i),mainItems[i],"",selected_==i);
    } else {
        const char* title=page_==Page::Character ? "Character" :
                          page_==Page::Mods ? "Mods" : "Worlds";
        Label(title,left,h*.116f,h*.074f,ivory,.3f);
        if(page_==Page::Character) {
            const auto& clips=scene_.Clips();
            for(int i=0;i<2;++i) {
                const auto r=CharacterTabBounds(i);
                Label(i?"Expression":"Motion",r.x+7,r.y+3,h*.032f,i==characterTab_ ? ivory : muted);
                DrawRectangleRec({r.x,r.y+r.height-2,r.width,i==characterTab_?2.f:1.f},i==characterTab_ ? bronze : Fade(muted,.3f));
            }
            const int end=std::min(firstRow_+visibleMotions,CharacterCount()-1);
            for(int i=firstRow_;i<end;++i) {
                const char* item=characterTab_?expressions[i]:ClipLabel(clips[i]);
                const char* mark=characterTab_?(i==expression_?"Active":""):(i==currentClip_?"Playing":"");
                Row(RowBounds(i-firstRow_),item,mark,selected_==i);
            }
            if(scene_.CanDress()) {
                Rectangle customize{left,h*.824f,RowBounds(0).width,h*.060f};
                DrawRectangleRec(customize,{49,47,43,229});DrawRectangleLinesEx(customize,1,Fade(bronze,.52f));
                Row(customize,"Edit appearance",controls_.Binding(10,false).c_str(),false);
            }
            DrawBackButton(selected_==CharacterCount()-1);
            if(CharacterCount()-1>visibleMotions)
                Label(TextFormat("%d - %d / %d",firstRow_+1,end,CharacterCount()-1),left+10,h*.77f,h*.019f,muted);
        } else if(page_==Page::Mods) {
            DrawMods(mods);
        } else {
            Label(notice_.c_str(),left,h*.245f,h*.029f,muted);
            DrawBackButton(true);
        }
    }
    auto key=[&](int index){auto keyName=controls_.Binding(index,false);return std::string(Tr(keyName.c_str()));};
    const char* hint=page_==Page::Character?
        TextFormat(Tr("%s   Motion / Expression     %s   Preview     %s   Back"),key(6).c_str(),key(4).c_str(),key(5).c_str()):
        main?TextFormat(Tr("%s / %s   Navigate     %s   Select"),key(0).c_str(),key(1).c_str(),key(4).c_str()):
            TextFormat(Tr("%s   Select     %s   Back"),key(4).c_str(),key(5).c_str());
    Label(hint,left,h*.92f,h*.020f,muted,.35f);
    if(main) {
        DrawIdentity();
        const float right=w-h*.033f;
        const float width=std::min(w*.21f,h*.35f);
        const float height=width*9.f/16.f;
        const Rectangle card{right-width,h*.895f-height,width,height};
        const std::array slides{creativeLandscape_,allyAccessBackgrounds_[0],allyAccessBackgrounds_[1],allyAccessBackgrounds_[2]};
        auto drawSlide=[&](Texture2D texture,float opacity){
            if(!IsTextureValid(texture))return;
            const float scale=std::max(width/texture.width,height/texture.height);
            const float sw=width/scale,sh=height/scale;
            DrawTexturePro(texture,{(texture.width-sw)*.5f,(texture.height-sh)*.5f,sw,sh},card,{},0,Fade(WHITE,opacity));
        };
        const int slide=int(allyAccessTime_/5.f)%slides.size();
        DrawRectangleRec(card,{18,24,26,255});
        drawSlide(slides[slide],1.f);
        const float blend=smoothFade((std::fmod(allyAccessTime_,5.f)-4.3f)/.7f);
        if(blend>0)drawSlide(slides[(slide+1)%slides.size()],blend);
        const float caption=height*.29f;
        DrawRectangleRec({card.x,card.y+height-caption,width,caption},{13,18,21,214});
        Label("Early Access",card.x+caption*.32f,card.y+height-caption*.83f,caption*.64f,ivory,.4f);
        DrawRectangleLinesEx(card,1.f,bronze);
        const char* version=TextFormat(Tr("Version %s"),ASHEN_VERSION);
        const float size=h*.022f;
        float tw=MeasureTextEx(font_,version,size,.4f).x;
        DrawRectangleRec({right-tw-h*.018f,h*.909f,tw+h*.018f,h*.048f},{17,23,25,190});
        Label(version,right-tw-h*.009f,h*.921f,size,ivory,.4f);
    }
    if(main || page_==Page::Character) DrawNameTag();
    drawMenuFade();
}
void TitleScreen::DrawPerformance(const PerformanceStats& stats) const{
    if(page_==Page::Splash)return;
    const float size=std::clamp(Height()*.019f,13.f,20.f);
    const float x=std::round(size*.7f),y=std::round(size*.7f),line=size*1.45f;
    std::array<std::string,5> rows;
    rows[0]=stats.fps>0?TextFormat("%.0f FPS   %.2f ms   P95 %.2f ms",stats.fps,stats.frameMs,stats.p95):Tr("Sampling frame times…");
    const std::string cpu=stats.fps&&stats.cpuPercent>=0?TextFormat("%.1f%%",stats.cpuPercent):"—";
    rows[1]=TextFormat("CPU %s    %s %.2f ms",cpu.c_str(),Tr("Update"),stats.update);
    constexpr double mib=1048576.;
    rows[2]=stats.ram?TextFormat("RAM %.0f MiB",stats.ram/mib):"RAM —";
    rows[3]=stats.hasVram?TextFormat("VRAM %.0f / %.0f MiB (%s)",stats.vram/mib,stats.budget/mib,Tr("budget")):"VRAM —";
#ifdef ASHEN_DIRECT_RENDERER
    constexpr auto backend="D3D12";
#else
    constexpr auto backend="GL";
#endif
    rows[4]=stats.gpuMs>=0?TextFormat("GPU (%s) %.2f ms    %d x %d",backend,stats.gpuMs,GetRenderWidth(),GetRenderHeight()):TextFormat("GPU (%s) N/A",backend);
    float width=0;for(const auto& row:rows)width=std::max(width,MeasureTextEx(font_,row.c_str(),size,.4f).x);
    DrawRectangleRec({x,y,width+size*1.6f,line*rows.size()+size*.45f},{13,23,28,225});
    for(size_t i=0;i<rows.size();++i)DrawTextEx(font_,rows[i].c_str(),{x+size*.8f,y+size*.25f+i*line},size,.4f,i==0?Color{243,210,145,255}:Color{225,233,228,255});
}
void TitleScreen::DrawCursorTile(int tile,Rectangle bounds) const{
    if(!cursorTiles_.id)return;
    DrawTexturePro(cursorTiles_,{float(tile%20*16),float(tile/20*16),16,16},bounds,{},0,WHITE);
}
void TitleScreen::Shutdown() {
    if(menuCursor_){glfwDestroyCursor(menuCursor_);menuCursor_=nullptr;}
    if(cursorTiles_.id)UnloadTexture(cursorTiles_);
    if(realm_&&page_==Page::Inventory)StowCarried();
    ClearGallery();audio_.Close();
    if(realm_ && (page_==Page::Playing || page_==Page::Arrival || page_==Page::Dying || page_==Page::Pause || page_==Page::Map || page_==Page::Inventory || page_==Page::Settings))realm_->Save(realmFile_);
    if(IsCursorHidden())EnableCursor();
    realmView_.Release();if(modeArt_.id)UnloadTexture(modeArt_);
    if(climateIcons_.id)UnloadTexture(climateIcons_);
    for(auto icon:orbitalIcons_)if(icon.id)UnloadTexture(icon);
    if(creativeLandscape_.id)UnloadTexture(creativeLandscape_);
    thumbnails_.Release();
    for(auto icon:dragonStatIcons_)if(icon.id)UnloadTexture(icon);
    for(auto icon:dragonOrderIcons_)if(icon.id)UnloadTexture(icon);
    if(inputPrompts_.id)UnloadTexture(inputPrompts_);
    UnloadTexture(seal_);
    if(titleLogo_.id)UnloadTexture(titleLogo_);
    for(auto logo:technologyLogos_)if(IsTextureValid(logo))UnloadTexture(logo);
    for(auto background:allyAccessBackgrounds_)if(IsTextureValid(background))UnloadTexture(background);
    UnloadTexture(uiWeave_);
    if(ownsNameFont_) UnloadFont(nameFont_);
    if (ownsFont_) UnloadFont(font_);
}
