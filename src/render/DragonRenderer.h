#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include "render/GoblinRagdoll.h"
#include "render/DragonTail.h"
#include "render/DragonClearance.h"
#include <array>
#include <map>
#include <vector>

namespace wilds {
class ItemContact;
class DragonRenderer {
public:
    bool Touches(const Dragon& dragon,const ItemContact& item) const;
    std::optional<RayCollision> Intersect(const Dragon& dragon,Ray ray) const;
    void Draw(const Dragon& dragon, Material terrain,const VoxelWorld& world);
    void DrawWingTrails(const VoxelWorld& world,Camera3D camera) const;
    struct RiderSockets {Matrix seat;std::array<Vector3,2> bridle;Vector3 torsoCenter;};
    RiderSockets RidingSockets(const VoxelWorld& world,const Dragon& dragon);
    bool BodyFitsAt(const VoxelWorld& world,const Dragon& d,float x,float y,float z);
    std::optional<MobView> Eyes(const Dragon& dragon,bool second) const;
    std::optional<Vector3> HeadLabel(const Dragon& dragon) const;
    Vector3 BreathSocket(const Dragon& dragon);
    struct CrestTip {Vector3 position,up;};
    std::vector<CrestTip> Crest(const Dragon& dragon) const;
    Texture2D Portrait(int slot,const Dragon& dragon,bool headOnly,double time);
    void GatherCorpseContacts(GoblinRagdoll::Contacts& contacts) const{
        for(auto& [id,body]:corpses_)body.AddContacts(contacts);
    }
    void UpdateCorpses(const VoxelWorld& world,const GoblinRagdoll::Contacts* contacts);
    void DrawCorpse(const DragonCorpse& corpse,Material terrain);
    Vector3 CorpseCenter(uint32_t id) const;
    void DrawNest(const DragonNest& nest,Material terrain);
    void Collect(const std::vector<Dragon>& live,float x=0,float z=0);
    void ResetInstances();
    void Clear();
private:
    struct Pose {Vector3 p;Quaternion q;Vector3 s;};
    struct Vertex {Vector3 p,n;Vector2 uv;float flex;};
    enum class JointDrive { Fixed, Neck, Head, Tail, Leg, Wing, Fin };
    struct FinBinding {
        int tip=-1;
        Matrix tipFromParent{},bindAxes{};
        float rearSweep=0;
        bool hinge=false;
        std::vector<float> weights;
    };
    struct PanelTie {int first=-1,second=-1,rim=-1;float weight=0,rimWeight=0;Vector3 a{},b{},edge{},normal{};};
    struct Bone {int parent;std::string name;JointDrive drive=JointDrive::Fixed;float weight=0,rollSpan=0,foldBearing=0;Pose rest;Vector3 panelTip{},foldTip{};bool tuckJoint=false;bool membrane=false,railAnchors=false,tailBranch=false,flightWing=false,rightHead=false,sole=false,hindLeg=false;std::vector<Vertex> vertices;std::vector<int> contacts;std::vector<PanelTie> ties;Matrix inverseBind{};int wingRoot=-1,panelProbe=-1,wingSide=0;FinBinding fin;};
    struct MembraneState {Vector3 last{}; DragonSpring bend;};
    struct Track {unsigned short bone;std::vector<Pose> frames;};
    struct Clip {std::string name;float duration;std::vector<Track> tracks;};
    struct Rig {
        std::vector<Bone> bones;
        std::vector<GoblinRagdoll::RigJoint> joints;
        std::vector<Matrix> Skeleton(const Dragon& dragon) const;
        std::vector<Clip> clips;
        std::array<int,DragonMotionCount> motions{};
        std::array<int,5> gestures{};
        std::vector<TailSocket> tailSockets;
        struct Scale {int joint,first;Vector3 tip;float along;};
        std::vector<Scale> crest;
        struct WingCycle {float top,bottom,end;};
        std::map<int,WingCycle> wingCycles;
        std::vector<std::pair<int,Quaternion>> foldedFingers;
        std::array<std::vector<int>,2> eyes;
        std::vector<DragonSurfaceRange> bodySurfaces;
        struct WingTip {int joint=-1,vertex=-1;Vector3 local{};float span=0;};
        std::array<WingTip,2> wingTips;
        struct TorsoBox { int joint; BoundingBox bounds; };
        struct RailPoint { int joint; Vector3 p; float radius; };
        std::vector<TorsoBox> torsoBoxes;
        Vector3 TorsoCenter(const std::vector<Matrix>& pose) const;
        std::map<int,std::vector<RailPoint>> wingRails;
        void KeepRailsOutside(std::vector<Matrix>& pose,float tucked) const;
        void BindSkeleton();
        struct WingKey {unsigned joint; std::array<Pose,2> sides;};
        std::vector<WingKey> rollPose;
        std::vector<std::pair<unsigned,Pose>> foldPose;
        std::array<std::vector<Quaternion>,DragonMotionCount> foldStart;
        std::vector<Pose> spreadPose;
        void AnimateFold(std::vector<Pose>& sample,DragonMotion motion,float clock,float amount) const;
        void LoadWingPose(const std::filesystem::path& path,bool rolling);
        void MeasureWingbeat();
        std::vector<Pose> Wingbeat(int clip,float phase) const;
        float GroundContact(const Dragon& dragon,const VoxelWorld& world,Matrix body,std::vector<Matrix>& pose) const;
        static void PrepareMembrane(Bone& bone);
        std::vector<Matrix> SkinTransforms(const std::vector<Matrix>& pose) const;
        static Vector3 SkinPanel(const PanelTie& tie,const std::vector<Matrix>& skin);
        std::map<int,Texture2D> skins;
        std::vector<std::string> coats;
        int vertices=0,muzzle=-1,saddle=-1,head=-1,otherHead=-1;
        Vector3 saddleTop{};
        int plasmaJaw=-1;
        Quaternion openJaw{};
        void Load(int breed);
        std::vector<Pose> Sample(int clip,float time,bool loop=true) const;
    };
    struct WingTrace {double time;std::array<Vector3,2> tips;float strength;bool start;};
    static constexpr float trailLifetime=.62f;
    struct Instance {
        std::vector<WingTrace> trail;
        bool emitting=false;
        Vector3 trailOrigin{};
        void TraceWings(const Rig& rig,const Dragon& d,Matrix body,float airspeed,float cruise,bool reset);
        DragonTail tail;std::vector<MembraneState> panels;double poseAge=-1;float groundLift=0;std::vector<Matrix> lastPose;Mesh mesh{};BoundingBox bounds{};int breed=-1;float phase=-1,flex=-2;DragonMotion motion=DragonMotion::Idle;};
    // Reuse the posed core for each candidate position in a step or swept impact.
    struct BodyProbe {uint32_t id=0;int breed=-1;double age=-1;std::vector<Vector3> triangles;};
    BodyProbe bodyProbe_;
    std::map<int,Rig> rigs_;
    std::map<uint32_t,Instance> instances_;
    Instance& PrepareBody(const Dragon& d,const GoblinPose* dead,float age,const VoxelWorld* world);
    std::map<uint32_t,GoblinRagdoll> corpses_;
    void DrawBody(const Dragon& dragon,Material terrain,const GoblinPose* dead,float age,const VoxelWorld* world);
    struct EggModel { Mesh mesh;Texture2D texture; };
    std::map<int,EggModel> eggs_;
    struct Preview {RenderTexture2D image{};Mesh mesh{};uint32_t id=0;int breed=-1;bool head=false;double next=0;};
    std::array<Preview,7> previews_{};
    Shader portraitShader_{};
    Material material_{};
    static Pose Mix(Pose a,Pose b,float u);
};
}

