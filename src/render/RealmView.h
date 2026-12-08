#pragma once
#include "render/DragonSpear.h"
#include "world/PlayerMotion.h"
#include "render/GoblinRenderer.h"
#include "render/FishRenderer.h"
#include "render/DragonRenderer.h"
#include "render/PlasmaEffects.h"
#include "render/ForgeEffects.h"
#include "world/VoxelLighting.h"
#include "render/TravelerAnimator.h"
#include "render/BlockLibrary.h"
#include "render/MineralGlow.h"
#include "render/FootEffects.h"
#include "render/WeatherEffects.h"
#include "render/StarSystem.h"
#include "render/GraphicsSettings.h"
#include "raylib.h"
#include <array>
#include <atomic>
#include <optional>
#include <future>
#include <memory>
#include <unordered_map>
#include <tuple>

class TitleScene;
namespace gfx { struct Fence; }
namespace wilds {
struct SceneryGeometry;
enum class TerrainDetail { Full, Surface, Horizon, DistantCanopy };
struct SurfaceArea {int ice=0,water=0;};
using ReflectiveSurfaces=std::map<float,SurfaceArea>;
class TerrainBaker;
class HorizonColumns;
struct SceneryProp {Block type;Cell pos;};
struct CanopyCell {Cell pos;Block type;Color tint;unsigned char exposed,turn;};
struct TerrainRange {BoundingBox bounds;int first,count;};
struct CreatureAim {uint32_t id;bool dragon;const char* name;int health,maximum;Vector3 label;
    Block icon=Block::Air,weapon=Block::Air;
    const char* activity="Idle";
    double age=0;bool female=false;const char* stage=nullptr;const char* disposition="Hostile";float distance=0;bool tamed=false,rideable=false;unsigned trust=0,meals=0;bool animal=false;
    DragonSpeeds speeds{};bool fish=false;};
struct Aim {
    Cell solid,adjacent;int64_t tumbleweed=-1;float hitY=.5f,hitX=.5f,hitZ=.5f;
    Cell PlacementCell(const VoxelWorld& world) const;
};
class RealmView {
public:
    ~RealmView();
    void SetHorizonStorage(const std::filesystem::path& worldFile){horizonStorage_=worldFile.parent_path()/".terrain-lod";}
    void Initialize(const BlockModel& leaf,const std::array<BlockModel,PlantCount>& plants,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,2>& torches,const std::array<BlockModel,3>& cacti,const DesertModels& desert,const std::filesystem::path& catalog={});
    void Reset();
    void UpdateWeather(const VoxelWorld& w,float dt,int radius,bool mist){weather_.Step(w,Follow(w),dt,radius,mist);}
    const WeatherEffects& Weather()const{return weather_;}
    void Release();
    int Build(VoxelWorld& world,int budget,bool streaming=false);
    bool TerrainSettled() const {
        return farChunks_>0&&sceneryQueue_.empty()&&sceneryJobs_.empty()&&residentJobs_.empty()&&horizonQueue_.empty()&&horizonJobs_.empty();
    }
    void TraceTerrainCoverage(const VoxelWorld& world) const;
    int ActiveViewDistance() const {return horizonRange_;}
    void BeginFrame(Rectangle view,const GraphicsSettings& graphics);
    void Present(Rectangle view);
    void Cosmos(float time,uint32_t seed,bool returning);
    void Landscape(TitleScene& renderer,VoxelWorld& world,float time,const GraphicsSettings& settings,bool highlight,Vector4 handMotion,int passage=0,float age=0,bool showSelection=true,Block benchPreview=Block::Air,bool placeFirst=false);
    Texture2D DragonPortrait(int slot,const Dragon& dragon,bool head,double time){return dragonRenderer_.Portrait(slot,dragon,head,time);}
    std::optional<MobView> GoblinEyes(const Goblin& g) const{return goblinRenderer_.Eyes(g);}
    std::optional<MobView> DragonEyes(const Dragon& d,bool second)const{return dragonRenderer_.Eyes(d,second);}
    bool DragonBodyFits(const VoxelWorld& w,const Dragon& d,float x,float y,float z){return dragonRenderer_.BodyFitsAt(w,d,x,y,z);}
    std::optional<float> DragonRayDistance(const Dragon& d,std::array<float,3> p,std::array<float,3> dir) const{
        auto hit=dragonRenderer_.Intersect(d,{{p[0],p[1],p[2]},{dir[0],dir[1],dir[2]}});
        if(!hit)return {};
        return hit->hit?hit->distance:-1.f;
    }
    Vector3 DragonMuzzle(const Dragon& d){return dragonRenderer_.BreathSocket(d);}
    void RestTraveler(TitleScene& scene,const VoxelWorld& world,float dt);
    void BeginDeath(TitleScene& scene,const VoxelWorld& world);
    void StepDeath(TitleScene& scene,const VoxelWorld& world,float dt,float age);
    void PrepareAfterlife(const GraphicsSettings& settings,float age);
    void DrawAfterlife(Rectangle view,float age);
    void DrawWounds(float width,float height,float strength);
    Camera3D deathCamera_{};
    Camera3D Camera(const Traveler& player) const;
    void EnterView(float yaw);
    void SyncRider(const TitleScene& scene,VoxelWorld& world);
    void Look(Traveler& player,Vector2 delta,bool change,bool orbit,float dt);
    void HammerImpact(bool perfect){hammerKickAge_=0;hammerKickStrength_=perfect?1.f:.72f;}
    void StepTraveler(TitleScene& renderer,VoxelWorld& world,const PlayerMotion& motion,const MoveInput& input,
                      BlockGesture gesture,Block usedItem,float dt,bool guard);
    const auto& Contacts() const{return footsteps_.Contacts();}
    bool Orbiting() const {return third_&&orbiting_;}
    std::optional<CreatureAim> AimedCreature(const VoxelWorld& world,float reach,bool includeAnimals=false) const;
    std::optional<Vector2> DamageLabel(const VoxelWorld& world,const DamageNumber& hit,int width,int height) const;
    Vector2 CreatureLabel(Vector3 anchor,int width,int height) const;
    std::array<Vector2,4> WorkbenchSlot(const WorkbenchGrid& grid,int index,int width,int height) const;
    bool WorkbenchReady(const WorkbenchGrid& grid) const{return benchAnchor_==grid.anchor&&!benchTravel_&&grid.Accessible();}
    std::optional<Vector2> WorkbenchLabel(const VoxelWorld& w,Cell anchor,int width,int height) const;
    std::optional<Aim> Target(const VoxelWorld& world,bool liquids=false) const;
private:
    GoblinRenderer goblinRenderer_;
    FishRenderer fishRenderer_;
    DragonRenderer dragonRenderer_;
    PlasmaEffects plasmaEffects_;
    ForgeEffects forgeEffects_;
    using PlantInstances=std::array<std::vector<Matrix>,PlantCount>;
    std::array<PlantInstances,Grid*Grid> vegetation_;
    struct LeafCard {
        std::array<unsigned char,16> sides{};
        std::array<Mesh,5> species{};
    };
    std::vector<LeafCard> leafCards_;
    struct CardContact {Vector3 center;float halfHeight;};
    std::array<std::vector<CardContact>,PlantCount+1> contactShapes_;
    std::array<std::vector<Mesh>,PlantCount> contactPlanes_;
    std::array<std::array<std::array<int,2>,64>,16> sparseLeafCards_{};
    std::vector<std::array<std::vector<Matrix>,5>> leafInstances_;
    std::map<int,Mesh> branchCubes_;
    std::array<std::map<Block,std::vector<Matrix>>,Grid*Grid> branches_;
    std::array<std::vector<Mesh>,PlantCount> grassVariants_;
    std::array<Mesh,5> leafCubes_{};
    float leafExtent_=1;
    std::array<std::vector<CanopyCell>,Grid*Grid> canopies_;
    std::array<std::vector<TerrainRange>,Grid*Grid> landRanges_;
    Texture2D flowMap_{};
    Vector2 flowOrigin_{};
    struct FoliageBend {Vector2 tilt{},velocity{},target{};};
    struct BentPlant {Block type=Block::Air;std::vector<FoliageBend> cards;};
    std::unordered_map<VoxelWorld::KeyType,BentPlant> foliageBends_;
    void StepFoliage(const VoxelWorld& world,float dt);
    static void ApplyFoliageBend(Matrix& pose,const FoliageBend& bend);
    struct WaterBend {Vector2 offset{},velocity{};};
    std::array<WaterBend,35*35> waterBends_{};
    float flowAge_=-1;
    struct DistantPatch {
        MineralGlowTexture oreGlow;
        Mesh mesh{},water{},glass{};BoundingBox bounds{},waterBounds{};
        ReflectiveSurfaces surfaceAreas;
        bool visible=true;
        double entered=0,leaving=0;
        uint64_t surveyStamp=0;
        TerrainDetail detail=TerrainDetail::Full;
        uint64_t lightVersion=0;
        std::shared_ptr<SurfaceSheet> survey;
        PlantInstances plants;
        std::vector<CanopyCell> canopy;
        std::vector<TerrainRange> ranges;
        std::map<Block,std::vector<Matrix>> trees;
    };
    struct ResidentJob{
        int slot;Cell origin;bool land,water;uint64_t lightVersion;
        std::future<std::shared_ptr<SceneryGeometry>> result;
    };
    std::vector<ResidentJob> residentJobs_;
    int StreamMeshes(VoxelWorld& world,int budget);
    void RelocateLand(const VoxelWorld& world,int chunk);
    struct TerrainJob{VoxelWorld::ChunkPos pos;uint64_t lightVersion;TerrainDetail detail;std::future<std::shared_ptr<SceneryGeometry>> result;};
    struct TerrainRequest{VoxelWorld::ChunkPos pos;float priority;TerrainDetail detail;};
    std::vector<TerrainRequest> sceneryQueue_;
    std::vector<TerrainJob> sceneryJobs_;
    std::array<ReflectiveSurfaces,Grid*Grid> surfaceAreas_{};
    std::array<Cell,Grid*Grid> meshOrigins_{},waterOrigins_{};
    std::array<uint64_t,Grid*Grid> meshLightVersions_{};
    uint64_t farLightRevision_=0;
    bool farOutdoors_=false;
    int horizonChunks_=0;
    uint64_t residentRevision_=1,farResidentRevision_=0;
    unsigned fullUploads_=0;
    double slowestUpload_=0;
    gfx::Fence* terrainFence_=nullptr;
    bool uploadedTerrain_=false;
    void ClearScenery();
    void RestartViewDistance(int chunks);
    std::vector<DistantPatch> fadingScenery_;
    double nextHorizonRevisionCheck_=0;
    uint64_t horizonRevision_=0;
    std::map<VoxelWorld::ChunkPos,DistantPatch> distant_;
    int farCenterX_=0,farCenterZ_=0,farChunks_=-1;
    std::shared_ptr<TerrainBaker> terrainBaker_;
    std::vector<VoxelWorld::ChunkPos> retiringScenery_;
    void UpdateDistance(const VoxelWorld& world,int chunks,int horizon);
    using HorizonKey=std::tuple<int,int,int>;
    std::filesystem::path horizonStorage_;
    Vector2 horizonForward_{};
    std::shared_ptr<HorizonColumns> horizonColumns_;
    struct HorizonJob{HorizonKey key;uint64_t stamp;std::shared_ptr<std::atomic_bool> cancelled;std::future<std::shared_ptr<SceneryGeometry>> result;};
    std::map<HorizonKey,DistantPatch> horizon_;
    std::vector<HorizonKey> horizonQueue_;
    std::vector<HorizonJob> horizonJobs_;
    int horizonCenterX_=0,horizonCenterZ_=0,horizonRange_=-1;
    Vector3 queueDirection_{};
    float cameraCone_=1.f;
    std::shared_ptr<HorizonColumns> ColumnCache(const VoxelWorld& world);
    void UpdateHorizon(const VoxelWorld& world,int chunks);
    std::array<Mesh,Grid*Grid> land_{},water_{},glass_{};
    std::array<MineralGlowTexture,Grid*Grid> oreGlow_{};
    MineralGlowTexture dropGlow_;
    std::vector<MineralGlowSource> dropGlowSources_;
    uint64_t dropGlowRevision_=0;
    uint64_t rayRevision_=2;
    bool third_=false,orbiting_=false;
    float swingRemaining_=0;
    bool swingLeft_=false,hitThisSwing_=false;
    Block swingItem_=Block::Air;
    bool ItemTouchesMob(const TitleScene& renderer,VoxelWorld& world,Block item,bool left) const;
    bool airborne_=false,lastRunning_=false,leftFootAhead_=false;
    int runJump_=0;
    float distance_=0,orbitYaw_=0,orbitPitch_=0,bodyYaw_=0,poseTime_=0;
    static constexpr float normalFov=67.f;
    float viewFov_=normalFov,releaseTime_=0,idleTime_=0;
    float hammerKickAge_=1.f,hammerKickStrength_=0.f;
    std::optional<Vector3> eyeOffset_;
    Vector3 mountedEye_{},mountedViewEye_{};
    std::optional<DragonRenderer::RiderSockets> ride_;
    Matrix riderFrame_{};
    float cameraBank_=0;
    Mesh reinSegment_{};
    void DrawReins(const TitleScene& scene,Shader shader) const;
    void UpdatePlayerCamera(const TitleScene& scene,const VoxelWorld& world,bool running,float dt);
    void UpdateSeat(const TitleScene& scene,const VoxelWorld& world);
    Block placedItem_=Block::Air;
    struct Chip {Vector3 origin,velocity;int tile;float age,size;};
    std::vector<Chip> chips_;
    struct Placement {Cell cell;Block type;float age;Block previous;};
    std::vector<Placement> placements_;
    Matrix DisplayPose(const VoxelWorld& world,Cell cell,Block type) const;
    void BuildChunk(VoxelWorld& world,int chunk,bool water);
    void DrawPlacementDust() const;
    void DrawBenchGhost(const VoxelWorld& w,const Camera3D& camera,bool placeFirst) const;
    void DrawChips(const Camera3D& camera);
    int placedSlot_=-1;
    Camera3D Follow(const VoxelWorld& world) const;
    FootEffects footsteps_;
    WeatherEffects weather_;
    Shader weatherShader_{};
    std::array<BlockModel,3+TreeLinkCount> treeParts_;
    std::array<BlockModel,3> cacti_;
    DesertModels desert_;
    Mesh tumbleweedMesh_{},kilnWood_{},furnaceDoor_{},furnaceGlass_{};
    std::optional<Cell> shaking_;
    Mesh miningMesh_{};
    float strikePhase_=0;
    std::array<Vector4,25> impactClip_{};
    Camera3D drawCamera_{};
    std::optional<Cell> benchAnchor_;
    Camera3D benchCameraFrom_{};
    float benchTravelStart_=0;
    bool benchTravel_=false;
    Camera3D WorkbenchCamera(const VoxelWorld& world,float aspect,float time);
public:
    void MiningPose(VoxelWorld& w,std::optional<Cell> cell,float phase);
    struct DropInfo {Block kind;int amount;Vector2 anchor;int wear;float distance;};
    void DrawInventoryIcon(int icon,Rectangle box,Color tint=WHITE)const;
    struct DropSurvey {std::optional<DropInfo> aimed;std::vector<DropInfo> stacks;};
    DropSurvey InspectDrops(const VoxelWorld& w,int width,int height)const;
    void DrawPreview(Block item,Rectangle box,float turn)const;
private:
    std::array<BlockModel,PlantCount> plants_;
    Texture2D atlas_{};
    struct MapPage {
        Texture2D texture{};
        std::array<uint64_t,64> stamps{};
        uint64_t used=0,surveyRevision=0;
        unsigned day=0;
        bool painted=false,needsUpload=true;
    };
    using MapPixels=std::array<Color,Chunk*Chunk>;
    struct MapJob {VoxelWorld::ChunkPos pos;uint64_t stamp;std::future<MapPixels> result;};
    std::map<VoxelWorld::ChunkPos,MapPage> mapPages_;
    std::vector<MapJob> mapJobs_;
    std::vector<VoxelWorld::ChunkPos> mapRequests_;
    size_t mapRequestHead_=0;
    std::set<VoxelWorld::ChunkPos> queuedMapTiles_;
    std::array<int,4> mapBounds_{};
    std::set<VoxelWorld::ChunkPos> mipPending_;
    uint64_t mapTick_=0,mapBuilds_=0,mapPans_=0;
    bool mapFullActive_=false,mapAllRequestsQueued_=false;
    Vector2 lastMapFocus_{};
    void ClearMapCache();
    MapPixels PaintSurvey(const SurfaceSheet& sheet,VoxelWorld::ChunkPos pos,uint32_t seed,float phase) const;
    void RememberSurvey(const VoxelWorld& world,VoxelWorld::ChunkPos pos,const MapPixels& pixels);
    RenderTexture2D mapBackdrop_{},mapResolve_{},mapBlurPass_{};
    Shader backdropBlur_{};
    int blurStep_=-1;
    std::array<Color,int(LastItem)+1> mapColors_{};

    StarSystem system_;
    Material terrain_{};
    Shader cosmic_{};
    Texture2D descentArt_{};
    Texture2D gearIcons_{};
    DragonSpear dragonSpear_;
    std::array<Mesh,int(LastItem)+1> held_{};
    std::array<BoundingBox,int(LastItem)+1> itemBounds_{};
    struct OutlinePoint { Vector3 position; int face; };
    std::array<Mesh,FragmentForms> fragmentMeshes_{};
    std::array<BoundingBox,FragmentForms> fragmentBounds_{};
    std::array<std::vector<OutlinePoint>,FragmentForms> fragmentRims_;
    std::array<std::vector<OutlinePoint>,int(LastItem)+1> outlines_;
    void BuildOutline(Block item);
    void DrawSelection(const VoxelWorld& world,const Camera3D& camera,Cell cell)const;
    Shader handShader_{};
    void DrawViewArm(const Model& player,Shader shader,Matrix transform,int side) const;

    Material handMaterial_{};
    void FirstPerson(const TitleScene& scene,const VoxelWorld& world,const GraphicsSettings& settings,float time,Vector4 motion,const std::array<Vector4,2>& plasma);
    Texture2D starlight_{},wounds_{};
    std::array<BoundingBox,Grid*Grid> landBounds_{},waterBounds_{};
    std::array<std::vector<float>,Grid*Grid> raySurfaces_;
public:
    void BreakParticles(Cell block,Block item);
    void Placed(Cell p,Block b,Block previous=Block::Air);
    void StepPlacement(VoxelWorld& w,float dt);
    void CaptureMapBackdrop(Rectangle viewport);
    void DrawMapBackdrop(Rectangle box) const;
    void PrepareMap(const VoxelWorld& world,Rectangle box,Vector2 focus,float span);
    void DrawMap(const VoxelWorld& world,Rectangle box,Vector2 focus,float span);
    float MapSpan(const VoxelWorld& world,int zoom);
    void DrawItem(Block item,Rectangle box) const;
private:
    RenderTexture2D frame_{};
    int width_=0,height_=0,filter_=-1;
    PlantInstances visiblePlantsScratch_{};
    std::map<Block,std::vector<Matrix>> visibleTreesScratch_;
    std::map<int,std::vector<Matrix>> coarseBranchesScratch_;
    std::vector<float> instanceColumnsScratch_;
};
}
