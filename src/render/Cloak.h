#pragma once
#include "raylib.h"
#include "render/MotionVectors.h"
#include <array>
#include <vector>
#include <string>

struct BodyBox {
    Vector3 center,extent; // bind-space box with a clearance margin
    Matrix frame,inverse;
    bool upper=false;
};
// Exit the union along a consistent outward ray, including overlapping joints.
Vector3 OutsideBody(Vector3 point,Vector3 outward,const std::vector<BodyBox>& body,bool upperOnly);
class Cloak {
public:
    void Configure(int style);
    void SetClip(const std::string& clip) {if(lastClip_!=clip) {reset_=true;lastClip_=clip;}}
    void Step(float dt,float time,Matrix shoulder,Vector3 wind,float floor,const std::vector<BodyBox>& body);
    void Draw(Shader shader,Texture2D print,Matrix world,MovingMeshes* capture=nullptr) const;
    void Release();
private:
    friend struct ContactAudit;
    static constexpr int cols=10,rows=13,count=cols*rows;
    struct Link {int a,b; float length;};
    std::array<Vector3,count> rest_{},points_{},previous_{};
    std::vector<Link> links_;
    Mesh mesh_{};
    Material material_{};
    int style_=0;
    bool reset_=true;
    float remainder_=0;
    Matrix previousShoulder_{};
    std::string lastClip_;
};
