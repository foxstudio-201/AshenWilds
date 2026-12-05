#pragma once
#include "raylib.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct SoleContact {Vector3 point{};float yaw=0;Vector2 size{.18f,.26f};};

class PlayerRig {
public:
    const std::vector<Matrix>& SkinMatrices() const {return skinMatrices_;}
    void Bind(Model& model);
    void Skin(Model& model,const std::vector<Transform>& pose);
    void SetExpression(int index) { expression_ = index; }
    void Blink() { manualBlink_ = 0; }
    void Face(std::vector<Transform>& pose, float time, float dt, Vector2 gaze);
    int MouthFrame() const {return features_[4]>.023f?2:features_[4]>.003f?1:0;}
    void Body(std::vector<Transform>& pose,bool female,const std::array<float,2>& sizes,float dt,float yaw);
    void PlaceRightHand(std::vector<Transform>& pose,Vector3 wrist) const;
    void GroundLegs(std::vector<Transform>& pose,float floor,float dt,const std::function<float(Vector3)>& surface);
    void Contacts(std::vector<Transform>& pose, const std::string& clip,
                  const std::function<float(Vector3)>& surface);
    std::array<SoleContact,2> Soles(const std::vector<Transform>& pose) const;
    Vector3 HeadTop(const std::vector<Transform>& pose) const;
    std::optional<Vector3> EyePosition(const std::vector<Transform>& pose) const;
private:
    using Pose = std::vector<Transform>;
    struct Probe { int bone; Vector3 local; };
    struct Limb { int upper=-1, middle=-1, end=-1; std::vector<Probe> sole;Vector2 size{.18f,.26f}; };
    std::array<Limb,4> limbs_;
    std::array<float,2> supportOffset_{};
    std::vector<std::vector<int>> branches_;
    std::vector<Matrix> inverseBind_, skinMatrices_, normalMatrices_;
    std::vector<Probe> headHull_;
    std::optional<Probe> eyeSocket_;
    struct FaceVertex { float* coordinate; float base, offset; };
    std::vector<FaceVertex> lidVertices_, mouthVertices_;
    std::vector<FaceVertex> pixelLids_;
    struct Spring {int bone=-1; bool ready=false; Vector3 tip{},velocity{};};
    std::array<Spring,2> breasts_{};
    int chestWrap_=-1;
    std::array<int,2> eyes_{}, lids_{}, brows_{}, lips_{};
    int head_=-1, jaw_=-1, expression_=0;
    Quaternion headBind_{};
    Vector2 eyesAim_{};
    float manualBlink_=1;
    std::array<float,5> features_{};
    void Rotate(Pose& pose, int root, Quaternion change) const;
    void Reach(Pose& pose, const Limb& limb, Vector3 target, Vector3 pole,bool knee=false) const;
    static Vector3 Point(const Pose& pose, const Probe& point);
};
