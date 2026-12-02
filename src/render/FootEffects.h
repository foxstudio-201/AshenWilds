#pragma once
#include "world/VoxelWorld.h"
#include "render/PlayerRig.h"
#include <array>

namespace wilds {
class FootEffects {
    struct Print {Vector3 point{};float angle=0,age=100;int tile=0;bool left=false;Vector2 size{};};
    struct Dust {Vector3 point{},velocity{};float age=1,scale=0;Color tint{};};
    std::array<Print,64> prints_{};
    std::array<Dust,48> dust_{};
    std::array<Vector3,2> snowFrom_{};
    std::array<bool,2> onSnow_{};
    std::array<int,2> lastSnow_{{-1,-1}};
    Texture2D puff_{};
    int nextPrint_=0,nextDust_=0,step_=0;
    std::array<bool,2> touching_{};
    std::array<Vector3,2> planted_{};
    std::array<Block,2> contacts_{};
    void Stamp(const VoxelWorld& w,Vector3 at,int side,Block ground,float yaw,float speed,Vector2 size);
    int Mark(Vector3 point,float yaw,int tile,int side,Vector2 size);
public:
    void Load();
    void Reset();
    void Release();
    void Step(const VoxelWorld& w,const std::array<SoleContact,2>& soles,float speed,bool grounded,float dt);
    const auto& Contacts() const {return contacts_;}
    void Bind(Shader shader) const;
    void Draw(const VoxelWorld& w,const Camera3D& camera) const;
};
}
