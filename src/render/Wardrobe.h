#pragma once
#include "core/Appearance.h"
#include "render/Cloak.h"
#include "render/CapePrint.h"
#include <string>
#include <vector>

class Wardrobe {
public:
    void Bind(Model& player);
    void Apply(Model& player,const Appearance& appearance);
    void SetMouthFrame(int frame);
    bool UsesPixelFace(Texture2D texture) const {return faceTexture_.id && texture.id==faceTexture_.id;}
    void Update(const std::vector<Matrix>& skin,float dt,float time,const std::string& clip,float floor,float yaw);
    void Draw(Shader shader,Matrix world,bool portrait=false,MovingMeshes* capture=nullptr,bool firstPerson=false) const;
    Vector2 SoleSize(int side,Vector2 bare) const;
    float HairClearance() const {return hairClearance_;}
    CapePrint print;
    void Release();
private:
    friend struct ContactAudit;
    struct Piece {Part part;int style,bone,mesh;std::string ink;bool sharedHair=false;
        bool Matches(int selected) const {return sharedHair?selected>0:selected==style;}
    };
    struct Feature {float* xyz;Vector3 original;int tile;};
    struct Collider {int bone;Vector3 center,extent;bool upper;};
    Model model_{};
    std::vector<Piece> pieces_;
    std::vector<Feature> features_;
    std::vector<Collider> colliders_,hairColliders_;
    BoundingBox scalp_{};
    std::vector<BodyBox> body_;
    int shoulder_=-1;
    std::vector<std::array<BoundingBox,2>> bootBounds_;
    std::vector<float> hairHeights_;
    float hairClearance_=0;
    Matrix hairFit_{},hairFrame_{};
    Image atlas_{};
    Texture2D skinTexture_{};
    Texture2D faceTexture_{};
    Image faceAtlas_{};
    struct SpriteMesh {Mesh* mesh;std::vector<float> original;};
    std::vector<SpriteMesh> sprites_;
    int mouthFrame_=-1;
    std::vector<Matrix> skin_;
    std::vector<Matrix> fit_;
    Mesh wornPiece_{};
    Material wornMaterial_{};
    std::array<int,15> wornBones_{};
    Appearance look_;
    struct HairGrid {
        struct Link {Vector3 direction{},velocity{},tangent{},shift{};};
        struct Cell {
            Vector3 rest{},posed{};
            Quaternion rotation{0,0,0,1};
            int row=0;
        };
        struct Corner {Vector3 rest{},posed{};int cell=0;};
        int style=0,mesh=0,parent=-1;
        std::string section;
        bool ready=false,bun=false,band=false;
        float rootY=0,edge=0,napeY=0;
        Vector3 attachment{};
        std::array<Vector3,4> previousRoots{};
        Matrix mount{};
        std::array<std::vector<Link>,4> chains;
        std::vector<Cell> cells;
        std::vector<Corner> corners;
        std::vector<int> indices;
        int surfaceVertices=0;
        std::vector<std::array<float,2>> contacts;
        void Bind(Mesh& modelMesh);
        void Pose(float dt,Matrix frame,Vector3 wind,const BoundingBox& scalp,const std::vector<BodyBox>& body);
        float ContactOffset(int row,float z) const;
        Matrix AttachmentAt(Vector3 p) const;
        void Sample(Vector3 p,Vector3& shift,Quaternion& rotation) const;
    };
    std::vector<HairGrid> hairGrids_;
    std::vector<BodyBox> hairBody_;
    std::vector<Vector3> deformed_,normals_;
    void UpdateHair(float dt,Matrix turn,Vector3 wind);
    Matrix inverseTurn_{};
    Cloak cloak_;
};
