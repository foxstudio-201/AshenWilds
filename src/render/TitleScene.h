#pragma once
#include <optional>

#include "raylib.h"
#include "render/PlayerRig.h"
#include "render/TravelerAnimator.h"
#include "render/Wardrobe.h"
#include "render/BlockLibrary.h"
#include "render/GraphicsSettings.h"
#include "render/HardwareFX.h"
#include <string>
#include "core/ModRegistry.h"

#include <functional>
#include <array>
#include <vector>

#include "world/VoxelWorld.h"
#include "render/WeatherEffects.h"
class TitleScene {
public:
    void Initialize(int width, int height, const ModRegistry& mods);
    void BeginFrame(float timeSeconds, const GraphicsSettings& settings, Texture2D titleBackdrop = {});
    enum class Pass { Shadow, MidShadow, LandscapeShadow, PointShadow, Reflection, Opaque };
    static constexpr size_t PlasmaLightSlot=12;
    using LocalLights=std::array<Vector4,PlasmaLightSlot+2>;
    static Shader LoadWorldShader(const char* vertexPath,const char* fragmentPath);
    void BindPointShadows(Shader shader,const GraphicsSettings& settings) const;
    Vector3 FogColor()const{return atmosphere_;}
    Vector2 FogRange()const{return fogRange_;}
    Vector4 ShadowSource() const {return shadowSource_;}
    int ShadowSourceSlot() const {return shadowSourceSlot_;}
    float SceneDaylight() const {return sceneDaylight_;}
    Vector3 DirectionalLight() const {return directionalLight_;}
    using GeometryPass = std::function<void(Shader shader,Pass pass)>;
    using WaterGeometry = std::function<void(Shader)>;
    void RenderView(float time,const GraphicsSettings& settings,const Camera3D& viewCamera,
                    Vector3 nearFocus,Vector3 farFocus,Vector3 fireLeft,Vector3 fireRight,const GeometryPass& draw,double phase=-1.f,float immersion=0,const WaterGeometry& water={},const wilds::ReflectionAreas& reflectionWeights={},LocalLights lights={},uint64_t casterRevision=0,const wilds::WeatherLook& weather={},const std::function<void(Texture2D)>& particles={},const wilds::WeatherEffects* pools=nullptr,bool inLava=false,const std::function<void()>& bloomOnly={},const std::function<void(bool)>& kilnSmoke={},float terrainReveal=0,Vector2 cameraFromPlayer={});
    HardwareFX& Hardware(){return hardware_;}
    void SetSpawnWave(Vector4 wave){spawnWave_=wave;}
    void ResetTravelerPose() { travelerAnimator_.Reset(); }
    void PoseTraveler(const char* motion,BlockGesture gesture,float time,float dt,float bodyYaw,float headYaw,float pitch,bool rightHeld=false,bool leftHeld=false,const wilds::VoxelWorld* ground=nullptr,const Vector3* forgeHand=nullptr,float attackRate=0,const char* upperPose=nullptr);
    void BeginRagdoll(Vector3 feet,float yaw);
    void StepRagdoll(const wilds::VoxelWorld& world,float dt,float time);
    std::array<SoleContact,2> FeetOnGround(Vector3 feet,float yaw) const;
    std::optional<Vector3> TravelerEyeOffset(float bodyYaw) const;
    void DrawTraveler(Shader shader,Vector3 feet,float bodyYaw,bool firstPerson=false,const Matrix* mount=nullptr);
    Matrix SwordTransform(Vector3 feet,float yaw,bool left) const;
    float PlayerScale() const {return playerScale_;}
    float FootOffset() const {return footOffset_;}
    bool TravelerGrip(Vector3 feet,float bodyYaw,Matrix& grip,bool left=false) const;
    Vector3 RiderHipOffset() const;
    void DrawFire(const Camera3D& camera,Vector3 base,float time,float size);

    const std::vector<std::string>& Clips() const { return clipNames_; }
    const std::array<BlockModel,wilds::PlantCount>& Plants() const {return plants_;}
    const auto& TreeParts() const {return treeParts_;}
    const DesertModels& Desert() const {return desert_;}
    const auto& Cacti() const {return cacti_;}
    const auto& Torches() const {return torches_;}
    const BlockModel& LeafBlock() const {return leafBlock_;}
    const Model& PlayerModel() const {return importedPlayer_;}
    unsigned PlayerRevision() const {return playerRevision_;}
    Texture2D Avatar() const { return portrait_.texture; }
    Vector2 LabelPosition() const { return labelPosition_; }
    void SetExpression(int value) { rig_.SetExpression(value); }
    void Blink() { rig_.Blink(); }
    void ShowPlayer(bool visible) {playerVisible_=visible;}
    bool CanDress() const {return canDress_;}
    void SetAppearance(const Appearance& appearance);
    void SetPlayerSkin(const std::filesystem::path& model);
    void SetFitting(bool enabled) {fitting_=enabled;turnGoal_=0;}
    CapePrint& Prints() {return wardrobe_.print;}
    float PreviewTurn() const {return turnGoal_;}
    void TurnPreview(float delta) {turnGoal_+=delta;}
    void SelectClip(int index);
    bool CanSampleDepth() const { return hasSceneDepth_; }
    bool HasImportedPlayer() const { return hasImportedPlayer_; }
    void EndFrame();
    void Shutdown();

private:
    Vector4 spawnWave_{};
    struct Ember { Vector3 position; float phase; float size; };

    void ResizeTargets(int width, int height);
    void UpdateQuality(const GraphicsSettings& settings);
    void DrawPointShadows(const LocalLights& lights,Vector3 eye,int quality,float time,uint64_t revision,const GeometryPass& draw);
    void UpdatePose(float timeSeconds, Rectangle view, bool cursorLook);
    void BuildTerrain();
    void BuildPlayer();
    void ReleasePlayer();
    std::filesystem::path playerOverride_;
    unsigned playerRevision_=0;
    void DrawWorld(bool depthOnly, float timeSeconds);
    void DrawWarrior(float timeSeconds);
    void SetSceneUniforms(float timeSeconds, const GraphicsSettings& settings,Vector3 eye,Vector3 fireLeft,Vector3 fireRight,Vector3 direction,Vector3 sun,float daylight,bool cycle,bool submerged);
    void LoadWorldTiles(const std::vector<BlockMaterial>& materials);
    void DrawBloom();
    void RenderWater(float time,float daylight,bool submerged,const wilds::ReflectionAreas& reflectionWeights,Vector3 light,const Camera3D& camera,const GeometryPass& draw,const WaterGeometry& water,const GraphicsSettings& settings,const LocalLights& lights,const wilds::WeatherEffects* pools);
    Matrix RenderMirror(RenderTexture2D& target,float level,const wilds::ReflectionArea& area,const Camera3D& camera,const GeometryPass& draw);
    float HeightAt(float x, float z) const;

    struct Node {int bone;Vector3 start,pos,prev;float radius;};
    struct Link {int a,b;float length;};
    std::vector<Node> joints_;
    std::vector<Link> links_;
    std::vector<Transform> collapsePose_;
    std::vector<int> owners_,aims_;
    Matrix bodyWorld_{},worldBody_{};
    float ragAccumulator_=0,ragYaw_=0;
    MotionVectors actorMotion_;
    MovingMeshes moving_;
    bool capturingMotion_=false;
    void CaptureBody(Matrix world);
    HardwareFX hardware_;
    Shader temporal_{};
    unsigned temporalFbo_=0;
    Matrix oldVP_{};
    Vector2 jitter_{},oldJitter_{};
    Vector3 oldEye_{};
    float sceneDaylight_=1.f;
    Vector3 directionalLight_{};
    float previousFrameTime_=0;
    bool hasHistory_=false,oldCycle_=false;
    int sample_=0;
    void JitterProjection() const;
    PlayerRig rig_;
    TravelerAnimator travelerAnimator_;
    Wardrobe wardrobe_;
    Appearance appearance_;
    bool playerVisible_=false, fitting_=false, canDress_=false, portraitDirty_=false;
    float previewTurn_=0,turnGoal_=0;
    void RefreshPortrait();
    RenderTexture2D portrait_{};
    Vector2 labelPosition_{};
    Vector3 PlayerToWorld(Vector3 point) const;
    float ContactHeight(Vector3 point) const;
    Camera3D camera_{};
    Camera3D shadowNearCamera_{};
    Camera3D shadowFarCamera_{};
    RenderTexture2D sceneTarget_{},opaqueCopy_{},smokeTarget_{},titleShadowTarget_{};
    bool smokeHasDepth_=false;
    std::array<RenderTexture2D,2> waterMirrors_{};
    std::array<float,2> mirrorHeights_{-10000.f,-10000.f};
    bool copyHasDepth_=false;
    Shader waterShader_{};
    unsigned int cloudVolume_=0;
    Texture2D waveNormals_{};
    std::array<RenderTexture2D,5> bloomLevels_{};
    RenderTexture2D radianceTarget_{},shaftTarget_{},cloudTarget_{};
    RenderTexture2D shadowNear_{};
    RenderTexture2D shadowFar_{};
    RenderTexture2D shadowLandscape_{};
    Vector3 landscapeShadowCenter_{},landscapeShadowDirection_{};
    float landscapeShadowSpan_=0;
    double landscapeShadowTime_=-1;
    struct CascadeFrame {
        double time=-1;
        Vector3 center{},direction{};
        uint64_t revision=0;
    };
    std::array<CascadeFrame,2> cascadeFrames_{};
    RenderTexture2D pointAtlas_{};
    struct ShadowRow {Vector4 light{};float time=0;uint64_t revision=0;};
    Vector3 atmosphere_{};
    Vector2 fogRange_{1400,1800};
    std::array<ShadowRow,std::tuple_size_v<LocalLights>> shadowRows_{};
    Vector4 shadowSource_{};
    int shadowSourceSlot_=-1;
    Shader sceneShader_{};
    Shader titleBackdropShader_{};
    Shader depthShader_{};
    Shader skyShader_{};
    Shader flameShader_{};
    Shader bloomShader_{},shaftShader_{};
    Shader radianceShader_{};
    Shader compositeShader_{};
    BlockModel leafBlock_;
    std::array<BlockModel,2> torches_;
    std::array<BlockModel,3> cacti_;
    DesertModels desert_;
    std::array<BlockModel,3+wilds::TreeLinkCount> treeParts_;
    std::array<BlockModel,wilds::PlantCount> plants_;
    std::vector<WorldBatch> world_;
    std::vector<BlockMaterial> worldMaterials_;
    std::vector<Texture2D> worldTiles_;
    Model cube_{};
    Model shadowReceiver_{};
    Model sphere_{};
    Model skyDome_{};
    Texture2D titleBackdrop_{};
    Model importedPlayer_{};
    std::array<Matrix, 3> lightMatrices_{};
    ModelAnimation* animations_ = nullptr;
    int animationCount_ = 0;
    std::vector<int> clipIndices_;
    std::vector<std::string> clipNames_;
    int headBone_ = -1;
    int rightHandBone_ = -1,leftHandBone_=-1,hipBone_=-1;
    std::vector<int> headBranch_;
    std::vector<unsigned> headMaskBuffers_;
    std::vector<Transform> pose_;
    Vector2 lookAngles_{};
    float lastPoseTime_ = 0;
    int shadowPixels_ = -1;
    int appliedFilter_ = -1;
    int clip_ = 0;
    double clipStart_ = -1.0;
    float playerScale_ = 1.0f;
    float footOffset_ = 0.0f;
    bool hasImportedPlayer_ = false;
    std::vector<Ember> embers_;
    std::array<int, 9> uniformLocations_{};
    int worldSurfaceLocation_ = -1;
    Vector3 playerPosition_{ 4.0f, 0.0f, 12.0f };
    bool initialized_ = false;
    bool hasSceneDepth_ = false;
    bool titleShadowEnabled_ = false;
    int targetWidth_ = 0;
    int targetHeight_ = 0;
};
