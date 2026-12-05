#include "world/LunarOrbits.h"
#include "render/FootEffects.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace wilds {
void FootEffects::Load(){
    puff_=LoadTexture("assets/textures/world/effects/step_dust.png");SetTextureFilter(puff_,TEXTURE_FILTER_BILINEAR);
}
void FootEffects::Reset(){prints_={};dust_={};nextPrint_=nextDust_=step_=0;touching_={};contacts_={};onSnow_={};lastSnow_={-1,-1};}
void FootEffects::Release(){UnloadTexture(puff_);}
int FootEffects::Mark(Vector3 point,float yaw,int tile,int side,Vector2 size){
    int i=nextPrint_;
    for(auto& last:lastSnow_)if(last==i)last=-1;
    prints_[i]={point,yaw,0,tile,side==0,size};
    nextPrint_=(i+1)%int(prints_.size());return i;
}
void FootEffects::Bind(Shader shader)const{
    std::array<Vector4,64> centers,shapes;
    int n=0;
    Vector4 bounds{1e20f,1e20f,-1e20f,-1e20f};
    for(const auto& m:prints_)if(m.age<9){
        centers[n]={m.point.x,m.point.y,m.point.z,m.angle};
        shapes[n++]={m.size.x,m.size.y,float(m.tile),std::clamp((9-m.age)/3.f,0.f,1.f)};
        float r=.5f*(m.size.x+m.size.y);
        bounds.x=std::min(bounds.x,m.point.x-r);bounds.y=std::min(bounds.y,m.point.z-r);
        bounds.z=std::max(bounds.z,m.point.x+r);bounds.w=std::max(bounds.w,m.point.z+r);
    }
    SetShaderValue(shader,GetShaderLocation(shader,"trackCount"),&n,SHADER_UNIFORM_INT);
    if(n){
        SetShaderValue(shader,GetShaderLocation(shader,"trackBounds"),&bounds,SHADER_UNIFORM_VEC4);
        SetShaderValueV(shader,GetShaderLocation(shader,"trackPose"),centers.data(),SHADER_UNIFORM_VEC4,n);
        SetShaderValueV(shader,GetShaderLocation(shader,"trackShape"),shapes.data(),SHADER_UNIFORM_VEC4,n);
    }
}
void FootEffects::Step(const VoxelWorld& w,const std::array<SoleContact,2>& soles,float speed,bool grounded,float dt){
    for(auto& mark:prints_)mark.age+=dt;
    for(auto& puff:dust_)if(puff.age<.82f){
        puff.age+=dt;puff.point.x+=puff.velocity.x*dt;puff.point.z+=puff.velocity.z*dt;puff.point.y+=puff.velocity.y*dt;
        puff.velocity.x*=std::exp(-dt*2);puff.velocity.z*=std::exp(-dt*2);
    }
    contacts_={};
    for(int side=0;side<2;++side){
        Vector3 at=soles[side].point;int x=int(std::floor(at.x)),z=int(std::floor(at.z));
        int y=int(std::floor(at.y+.11f));
        auto ground=w.BodyMaterial(x,y,z);
        auto heightAtSole=[&]{
            const int form=ground==StoneFragments?FragmentForm(w.recipe.seed,{x,y,z}):-1;
            return BlockSurface(ground,at.x-x,at.z-z,form);
        };
        float localHeight=heightAtSole();
        if(localHeight<=0||at.y+.11f<y+localHeight){
            ground=w.BodyMaterial(x,--y,z);
            localHeight=heightAtSole();
        }
        const float surface=y+localHeight;
        bool down=grounded && !w.player.flying && IsSolid(ground) && !w.Water(x,y+1,z)
            && at.y-surface<(touching_[side]?.103f:.067f);
        if(down&&!touching_[side]){
            at.y=surface+.006f;planted_[side]=at;contacts_[side]=BuildingMaterial(ground);Stamp(w,at,side,contacts_[side],soles[side].yaw,speed,soles[side].size);
        }
        if(down&&touching_[side]&&speed<.2f){
            for(auto& mark:prints_)if(mark.left==(side==0)&&mark.age<9&&std::abs(mark.point.x-planted_[side].x)+std::abs(mark.point.z-planted_[side].z)<.001f)mark.age=0;
        }
        bool snow=grounded&&!w.player.flying&&BuildingMaterial(ground)==Block::Snow&&at.y-surface<.46f&&!w.Water(x,y+1,z);
        if(snow){
            at.y=surface;
            auto from=snowFrom_[side];float dx=at.x-from.x,dz=at.z-from.z,d=std::hypot(dx,dz);
            if(!onSnow_[side]||std::abs(from.y-surface)>.04f||d>1.4f){
                lastSnow_[side]=Mark(at,soles[side].yaw,5,side,soles[side].size);snowFrom_[side]=at;
            }else if(d>.065f){
                float angle=std::atan2(dx,-dz);
                int previous=lastSnow_[side];bool extend=false;
                if(previous>=0){
                    auto& m=prints_[previous];
                    extend=m.age<1&&std::cos(angle-m.angle)>.985f&&m.size.y<1.05f;
                    if(extend){m.point.x+=dx*.5f;m.point.z+=dz*.5f;m.size.y+=d;m.age=0;}
                }
                if(!extend)lastSnow_[side]=Mark({(from.x+at.x)*.5f,surface,(from.z+at.z)*.5f},angle,5,side,{soles[side].size.x,d+soles[side].size.y});
                snowFrom_[side]=at;
            }else if(speed<.2f&&lastSnow_[side]>=0)prints_[lastSnow_[side]].age=0;
        }
        onSnow_[side]=snow;
        touching_[side]=down;
    }
}
void FootEffects::Stamp(const VoxelWorld& w,Vector3 at,int side,Block ground,float yaw,float speed,Vector2 size){
    ++step_;
    int kind=ground==Block::Sand?0:ground==Block::Gravel?1:ground==Block::Mud?2:-1;
    if(kind>=0)Mark(at,yaw,kind==0?4:kind==1?21:22,side,size);
    if(speed<4.64f)return;
    Color tone=kind==0?Color{220,187,136,255}:kind==2?Color{181,151,122,255}:kind==1?Color{205,195,176,255}:Color{199,174,141,255};
    for(int i=0;i<3;++i){
        unsigned hash=Hash(step_,i,uint32_t(w.recipe.seed));float angle=(hash%628)*.01f,spread=.76f+((hash>>9)%64)*.01f;
        Vector3 velocity{std::cos(angle)*spread-std::sin(yaw)*.68f,.52f+((hash>>18)%62)*.01f,std::sin(angle)*spread+std::cos(yaw)*.68f};
        auto point=at;point.y+=.105f;point.x+=.13f*std::cos(angle);point.z+=.13f*std::sin(angle);
        dust_[nextDust_]={point,velocity,0,.34f+((hash>>6)%25)*.01f,tone};nextDust_=(nextDust_+1)%int(dust_.size());
    }
}
void FootEffects::Draw(const VoxelWorld& w,const Camera3D& camera) const{
    float k=.42f+.58f*std::clamp(eaturm::solarDirection(camera.position,w.OrbitalDay()).y+.15f,0.f,1.f);
    rlDrawRenderBatchActive();rlDisableDepthMask();rlDisableBackfaceCulling();
    for(auto& puff:dust_)if(puff.age<.82f){
        Color c=ColorBrightness(puff.tint,k-1);c.a=(unsigned char)(246*std::clamp(1-puff.age/.82f,0.f,1.f));
        DrawBillboard(camera,puff_,puff.point,puff.scale*(.9f+2.1f*puff.age),c);
    }
    rlDrawRenderBatchActive();rlEnableBackfaceCulling();rlEnableDepthMask();
}
}
