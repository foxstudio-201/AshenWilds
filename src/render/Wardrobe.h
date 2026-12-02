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
    struct Piece {Part part;int style,bone,mesh;std::string ink;};
    struct Feature {float* xyz;Vector3 original;int tile;};
    struct Collider {int bone;Vector3 center,extent;bool upper;};
    struct GenderVertex {float* xyz;Vector3 original;float torso=0,hips=0;};
    std::vector<GenderVertex> genderVertices_;
    Model model_{};
    std::vector<Piece> pieces_;
    std::vector<Feature> features_;
    std::vector<Collider> colliders_;
    std::vector<BodyBox> body_;
    int shoulder_=-1;
    std::vector<std::array<BoundingBox,2>> bootBounds_;
    std::vector<float> hairHeights_;
    float hairClearance_=0;
    Image atlas_{};
    Texture2D skinTexture_{};
    Texture2D faceTexture_{};
    Image faceAtlas_{};
    struct SpriteMesh {Mesh* mesh;std::vector<float> original;};
    std::vector<SpriteMesh> sprites_;
    int mouthFrame_=-1;
    std::vector<Matrix> skin_;
    Mesh wornPiece_{};
    Material wornMaterial_{};
    std::array<int,15> wornBones_{};
    Appearance look_;
    struct Lock {
        int style=0,bone=-1;bool upward=false,ready=false;
        std::vector<int> meshes;
        Vector3 anchor{},restTip{},tip{},velocity{};
    };
    std::vector<Lock> locks_;
    std::vector<Vector3> deformed_,normals_;
    void UpdateHair(float dt,Matrix turn,Vector3 wind);
    Matrix inverseTurn_{};
    Cloak cloak_;
};
