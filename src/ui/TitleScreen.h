#pragma once
#include "render/TitleScene.h"
#include "core/PlayerSkinImport.h"
#include "core/CharacterLibrary.h"
#include "core/Controls.h"
struct PerformanceStats;
#include "core/GameAudio.h"
#include "render/RealmView.h"
#include "world/PlayerMotion.h"
#include <memory>
#include <future>
#include <map>
#include "render/LookThumbnails.h"
#include <string>
#include <utility>
#include <filesystem>
#include <vector>
#include <set>

struct GLFWcursor;

enum MenuIcon { AccessoriesIcon=PartCount, MaleIcon, FemaleIcon, LanguageIcon };

class TitleScreen {
public:
    TitleScreen(TitleScene& scene, GraphicsSettings& graphics) : scene_(scene), graphics_(graphics) {}
    void Initialize(const std::filesystem::path& profile,const std::filesystem::path& graphicsPath,bool readSaved);
    void InputCharacter(int codepoint);
    void Update(float deltaSeconds, ModRegistry& mods);
    std::pair<std::string,std::string> DiscordStatus() const;
    void PrepareModelSlots();
    void DrawPerformance(const PerformanceStats& stats) const;
    void Draw(const ModRegistry& mods);
    void Shutdown();
    void BeginFrame(float time);
    double MapPrepareMs() const {return mapPrepareMs_;}
    bool ReadingWorld() const {return realmRead_.valid();}
    bool TerrainSettled() const {return page_==Page::Playing&&realm_&&realm_->SimulationChunksReady()&&realmView_.TerrainSettled();}
    void ReplayTurnAround(){
        if(page_==Page::Playing&&realm_)realmView_.Look(realm_->player,{PI,0},false,false,0);
    }
    void TraceTerrainCoverage() const {
        if(page_==Page::Playing&&realm_)realmView_.TraceTerrainCoverage(*realm_);
    }
    bool ShouldQuit() const { return shouldQuit_; }
private:
    bool BeginRealmFrame(float time);
    double mapPrepareMs_=0;
    void DrawPage(const ModRegistry& mods);
    void UpdateMods(ModRegistry& mods,bool click,Vector2 mouse);
    void DrawMods(const ModRegistry& mods);
    void FinishSkinImport(ModRegistry& mods);
    void BeginSkinImport(ModRegistry& mods,const std::filesystem::path& source);
    void EquipSkin(ModRegistry& mods,const std::string& id);
    Rectangle ModControl(int column,int row,int columns=1)const;
    int modTab_=0,skinTab_=0,modOffset_=0;
    std::string modStatus_;
    std::future<SkinImportResult> skinJob_;
    enum class Page { Splash, Name, Dressing, Main, Profile, Character, Mods, Settings, Notice, Modes, Setup, WorldLoading, Arrival, Dying, Playing, Pause, Inventory, Map, Load };
    wilds::RealmView realmView_;
    std::unique_ptr<wilds::VoxelWorld> realm_;
    wilds::Recipe recipe_;
    std::vector<wilds::Entry> worlds_;
    std::filesystem::path realmFile_;
    Texture2D modeArt_{},creativeLandscape_{},climateIcons_{};
    float orbit_=0,waterClock_=0,saveClock_=0,swingTime_=0,equipTime_=0;
    bool soulJourney_=false,returningSoul_=false;
    float passage_=0,damage_=0,heartbeat_=0;
    void BeginArrival();
    void BeginDeath();
    struct PickupNotice { wilds::Block item; int count; float age=0,slide=0,position=-.35f; bool pending=true; };
    std::vector<PickupNotice> pickupVisible_;
    float pickupSpacing_=0,regionTime_=0,regionDwell_=0;
    std::string currentRegion_,candidateRegion_;
    void UpdateTravelNotices(float dt,const std::vector<wilds::Stack>& collected,bool visible);
    void DrawTravelNotices();
    float itemLabelTime_=0;
    wilds::PlayerMotion motion_;
    bool captureLook_=false;
    std::array<bool,2> guiHeldAction_{};
    wilds::Stack carried_{};
    int carryOrigin_=-1,packFocus_=9,dragButton_=-1,pickedFrom_=-1;
    bool dragByKeyboard_=false;
    std::vector<int> spreadSlots_;
    bool quickSweep_=false;
    std::set<int> sweptSlots_;
    bool QuickTransfer(int source);
    void EndPackGesture();
    void StowCarried();
    void UpdateSlotPointer(int hover,bool outside,wilds::Block catalogueItem=wilds::Block::Air);
    int SpreadPreview(int slot) const;
    void DrawCarried(Vector2 mouse);
    bool catalogue_=false,artifacts_=false,searchFocus_=false,scrollDrag_=false;
    bool tabDrag_=false;
    float tabGrab_=0,tabWheel_=0;
    int tabOffset_=0,catalogueTab_=0,catalogueRow_=0,recipePage_=0;
    std::string itemQuery_,packMessage_;
    Rectangle PackRect(float x,float y,float w,float h) const;
    void PackText(const char* text,Rectangle box,float size,Color color,bool centered=false) const;
    int HoverPack(Vector2 mouse) const;
    void OpenPack();
    bool recipeBook_=false;
    int recipeGroup_=0,recipeScroll_=0;
    void RecipeBook(Vector2 mouse,bool draw);
    void DrawCatalogue(Vector2 mouse);
    void UpdateCatalogue(Vector2 mouse);
    std::vector<wilds::Block> CatalogueItems()const;
    Appearance WornLook()const;
    Rectangle PackSlot(int i) const;
    uint32_t dragonWheel_=0,dragonTargeting_=0;
    bool dragonRoster_=false;
    float dragonWheelAge_=0;
    std::array<Texture2D,7> dragonOrderIcons_{};
    std::array<Texture2D,9> dragonStatIcons_{};
    const char* GroundSpeedText(wilds::DragonSpeeds speeds) const;
    const char* FlightSpeedText(wilds::DragonSpeeds speeds) const;
    float dragonScroll_=0,dragonThumbGrab_=0;
    bool draggingDragonThumb_=false;
    float rideSlide_=0;
    std::optional<wilds::Dragon> ridePortrait_;
    std::array<Texture2D,7> dragonPictures_{};
    std::string summonMessage_;
    std::vector<const wilds::Dragon*> OwnedDragons() const;
    void PrepareDragonCards(float time);
    void DrawDragonCards();
    void UpdateDragonCards(Vector2 mouse);
    void DrawDragonWheel();
    void UpdateDragonWheel(Vector2 mouse);
    void DrawMountPanel();
    void DrawPack();
    void DrawWorkbench(Vector2 mouse);
    Rectangle HoloCard(Vector2 anchor,float width,float height,bool flip=false) const;
    void DrawHoloLeader(Vector2 anchor,Rectangle card) const;
    void DrawWorkbenchLabels(std::optional<Rectangle> inspected,const std::optional<wilds::Aim>& aim);
    void DrawForgeMeter();
    void DrawClimate(Rectangle area);
    void DrawItemCard(Rectangle card,wilds::Stack stack);
    bool nextSwordLeft_=false,guardCursor_=false;
    void DrawItemTooltip(wilds::Stack stack,Vector2 cursor);
    void UpdatePack(Vector2 mouse);
    void ReturnToGame();

    Vector2 mapFocus_{},mapGrab_{},mapOrigin_{};
    bool mapDragging_=false;
    int mapZoom_=1;
    int info_=-1,worldFocus_=0,worldOffset_=0,progress_=0;
    bool advanced_=false, loadingSaved_=false,replaceWorldText_=false;
    std::string seedText_,worldError_;
    float modeAge_=0,createFade_=-1;
    int hoveredMode_=-1,hoveredWorld_=-1;
    bool confirmDelete_=false,previewPending_=false,mapRoster_=false;
    std::map<std::filesystem::path,Texture2D> worldPreviews_;
    std::unique_ptr<wilds::VoxelWorld> survey_;
    std::filesystem::path surveyFile_,previewReadFile_;
    using WorldRead=std::future<std::unique_ptr<wilds::VoxelWorld>>;
    WorldRead previewRead_,realmRead_;
    unsigned readFrames_=0;
    bool FinishRealmRead();
    std::array<float,6> worldLift_{};
    Rectangle WorldCard(int slot) const;
    Rectangle TrashButton(Rectangle card) const;
    void UpdateGallery(float dt,Vector2 mouse,bool click,bool enter,bool back,int horizontal,int vertical);
    void DrawGallery();
    void ClearGallery();
    bool PrepareGallery(float time);
    void SavePreview(const std::filesystem::path& world);
    bool OnRealmPage() const;
    bool PlaysOrigin() const;
    void DrawRealmUI();
    void DrawHotbar();
    bool chatOpen_=false;
    std::string chatInput_,chatDraft_;
    size_t chatCursor_=0,chatRecall_=0;
    int chatScroll_=0;
    float chatVisible_=0;
    void ChatCharacter(int code);
    bool UpdateChat();
    void DrawChat() const;
    void UpdateRealm(float delta,bool click,Vector2 mouse);
    void WalkRealm(float delta);
    void OpenRealms(bool load);
    void StartRealm();
    void EnterRealm();
    void WorldCharacter(int code);
    Rectangle RealmBox(float x,float y,float w,float h) const;
    Rectangle ModeCard(int i) const;
    Rectangle ChartBounds() const;
    bool InOrbitalChart() const;
    Vector2 MapPlayerFocus() const;
    void DrawOrbitalMap(Rectangle box,Vector2 focus,float span,bool compact);
    std::array<Texture2D,8> orbitalIcons_{};
    void WorldParagraph(const char* text,Rectangle rect,float size,Color tint) const;
    enum class Action { Value, Window, WindowSize, Vsync, FrameCap, Preset, Info, Language, Binding, Deadzone, Slider, Brightness };
    struct Option { const char* label; std::string value; Action action=Action::Info; int GraphicsSettings::*member=nullptr; int count=0; const char* section=nullptr; int binding=-1; int minimum=0; bool disabled=false; };
    std::vector<Option> GraphicsOptions(int group,int section) const;
    std::vector<Option> SettingsRows() const;
    void Change(const Option& option,int dir);
    float Left() const;
    float Height() const;
    float Width() const;
    void Enter(Page page);
    void Back();
    void Activate();
    void Label(const char* text, float x, float y, float size, Color color, float spacing = 1) const;
    void Row(Rectangle rect, const char* name, const char* value, bool selected) const;
    Rectangle RowBounds(int index) const;
    void OpenProfile();
    void UpdateProfile(bool click,Vector2 mouse);
    void DrawProfile();
    void BeginDetails();
    void FocusDetail(int field);
    void DetailCharacter(int code);
    bool CommitLibrary(CharacterLibrary next);
    void ApplySkin(int index);
    void DrawModelSlot(Rectangle box,int index,bool active) const;
    Rectangle BackButton() const;
    void DrawBackButton(bool focused) const;
    Rectangle ProfileBox(float x,float y,float w,float h) const;
    Rectangle ProfileEntry(int field) const;
    Rectangle ProfileGenderButton(int index) const;
    Rectangle SkinSlot(int slot) const;
    Rectangle PartTab(int index) const;
    Rectangle StyleSlot(int index) const;
    void OpenName();
    void ConfirmName();
    void DrawName();
    void DrawIdentity();
    void DrawNameTag();
    void UpdateName(bool click, Vector2 mouse);
    Rectangle AvatarBounds() const;
    Rectangle NameButton() const;
    Rectangle GenderButton(int index) const;
    void DrawGenderButton(Rectangle box,int index,bool selected) const;
    std::string chosenGender_;
    GameAudio audio_;
    float strokeClock_=0,brushClock_=0;
    bool wetBefore_=false;
    float miningCooldown_=0,miningProgress_=0;
    wilds::Block miningTool_=wilds::Block::Air;
    std::optional<wilds::Cell> miningTarget_;
    Controls controls_;
    std::filesystem::path preferencesPath_,graphicsPath_;
    std::string prefError_;
    std::map<std::string,std::string,std::less<>> vietnamese_;
    int bindingCapture_=-1,captureModifier_=0;
    Texture2D inputPrompts_{};
    Texture2D cursorTiles_{};
    GLFWcursor* menuCursor_=nullptr;
    enum class ActionTile { Sword=106, Pickaxe=108, Shovel=109, Hammer=110, Axe=111, Hand=134 };
    void DrawCursorTile(int tile,Rectangle bounds) const;
    int sliderGrab_=-1;
    bool brightnessOpen_=false;
    float settingsScroll_=0,settingsGrab_=-1;
    bool Pressed(int key) const;
    void LoadPreferences(bool readSaved);
    void SavePreferences();
    void DrawPreferences();
    void UpdatePreferences(bool click,Vector2 mouse);
    const char* Tr(const char* text) const;
    void PanelSurface(Rectangle box) const;
    void IconButton(Rectangle box,int icon,const char* title,bool active,Color accent=BLANK) const;
    int hairPage_=0;
    void OpenDressing(Page destination,bool first,bool create=false);
    void UpdateDressing(bool click,Vector2 mouse);
    void DrawDressing();
    Rectangle DressingTab(int tab) const;
    Rectangle DressingRow(int row) const;
    Rectangle DyeSwatch(int dye) const;
    Rectangle DressButton(int index) const;
    void SaveDressing();
    enum class Editor { None, Color, Print };
    Editor editor_=Editor::None;
    Part editedPart_=Part::Hair;
    StyleChoice originalColor_{};
    Vector3 hsv_{};
    std::string editorText_,editorError_;
    bool textFocus_=false,replaceText_=false;
    int dragging_=-1,layer_=0,firstLayer_=0;
    float turnBeforePrint_=0;
    void OpenEditor(Editor editor,Part part);
    void UpdateEditor(bool click,Vector2 mouse);
    void DrawEditor();
    void EditorCharacter(int code);
    void ImportLayers(const std::vector<std::filesystem::path>& files);
    Rectangle EditorBox(float x,float y,float width,float height) const;
    Rectangle ChestSlider(int side) const;
    Rectangle PrintCanvas() const;
    void EditorButton(Rectangle rect,const char* title,bool active=false) const;
    CharacterLibrary library_;
    LookThumbnails thumbnails_;
    std::filesystem::path libraryPath_;
    int galleryPage_=0,galleryCursor_=0,detailField_=0;
    bool newSkin_=false,editingDetails_=false,replaceDetail_=false;
    std::array<std::string,2> details_;
    int detailGender_=-1;
    std::size_t detailCursor_=0;
    float detailBlinkStart_=0;
    std::string profileError_;
    Appearance savedLook_,draftLook_;
    Page afterDress_=Page::Main;
    bool outfitSaved_=false, firstDress_=false;
    int dressTab_=0, dressPart_=0, motionPreview_=0;
    std::string dressError_;
    std::filesystem::path outfitPath_;
    int CharacterCount() const;
    void CharacterTab(int index);
    Rectangle CharacterTabBounds(int index) const;
    std::filesystem::path profilePath_;
    std::string name_, editName_, nameError_;
    Font nameFont_{};
    bool ownsNameFont_=false;
    int characterTab_=0, firstRow_=0, expression_=0;
    Page returnPage_=Page::Main;
    TitleScene& scene_;
    GraphicsSettings& graphics_;
    Font font_{};
    Texture2D seal_{},titleLogo_{},uiWeave_{};
    void DrawGameTitle(Rectangle box) const;
    std::array<Texture2D,3> technologyLogos_{};
    std::array<Texture2D,3> allyAccessBackgrounds_{};
    bool ownsFont_ = false, shouldQuit_ = false;
    float elapsed_ = 0, fade_ = 0, allyAccessTime_ = 0;
    float splashReveal_ = 0;
    Page page_ = Page::Splash;
    int selected_ = 0, lastMain_ = 0, tab_ = 0, currentClip_ = 0;
    std::string notice_;
};
