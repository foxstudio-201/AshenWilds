#include "render/Wardrobe.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>

struct ContactAudit {
    static bool hairCells(Model& player,const char* file) {
        Wardrobe w;
        w.Bind(player);
        Appearance look;
        std::vector<Matrix> skin(player.boneCount,MatrixIdentity()),inverse(player.boneCount);
        for(int b=0;b<player.boneCount;++b)inverse[b]=MatrixInvert(joint(player.bindPose[b]));
        int count=0;
        auto clips=LoadModelAnimations(file,&count);
        auto run=std::find_if(clips,clips+count,[](auto& clip){return std::string_view(clip.name)=="RunForward";});
        if(run==clips+count)return false;
        const auto bases=std::count_if(w.pieces_.begin(),w.pieces_.end(),[](const auto& p){return p.sharedHair;});
        bool valid=bases==1;
        for(auto& p:w.pieces_)if(p.sharedHair)
            for(int style=0;style<int(OptionsFor(Part::Hair).styles.size());++style)valid &= p.Matches(style)==(style>0);
        for(int style=1;style<int(OptionsFor(Part::Hair).styles.size());++style) {
            look[Part::Hair].style=style;w.Apply(player,look);
            float frontEdge=0,backAnchor=0,backTip=0,frontSweep=0,scalpDepth=0,rise=0,penetration=0,edgeError=0,restError=0;
            std::vector<Vector3> settled;size_t sample=0;
            for(int f=0;f<=290;++f) {
                bool running=f>=1 && f<=110;
                float yaw=f>70 && f<=110?45.f*std::sin((f-70)*.16f):0;
                for(int b=0;b<player.boneCount;++b)
                    skin[b]=running && f>50?MatrixMultiply(inverse[b],joint(run->framePoses[(f-51)%run->frameCount][b])):MatrixIdentity();
                w.Update(skin,1.f/60,f/60.f,running?"RunForward":"Idle",0,yaw);
                if(f!=0 && f!=50 && f!=290 && (f<51 || f>114 || f%2))continue;
                for(const auto& grid:w.hairGrids_)if(grid.style==style) {
                    for(const auto& point:grid.corners) {
                        const auto& cell=grid.cells[point.cell];
                        const float motion=Vector3Distance(point.posed,point.rest);
                        if(f==0)settled.push_back(point.posed);
                        if(f==290)restError=std::max(restError,Vector3Distance(point.posed,settled[sample++]));
                        if(grid.parent<0 && cell.row==0 && motion>1e-5f)valid=false;
                        if(f==50 && grid.parent<0 && cell.row==1) {
                            if(point.rest.z>.15f)frontEdge=std::max(frontEdge,motion);
                        }
                        if(grid.parent<0 && cell.rest.z>0 && point.posed.x>w.scalp_.min.x && point.posed.x<w.scalp_.max.x &&
                           point.posed.y>w.scalp_.min.y && point.posed.y<w.scalp_.max.y && cell.row>0) {
                            scalpDepth=std::max(scalpDepth,std::min(cell.rest.z-.5f*grid.edge,w.scalp_.max.z)-point.posed.z);
                        }
                        if(grid.parent<0 && cell.rest.z<=0 && cell.rest.y>=grid.napeY)
                            backAnchor=std::max(backAnchor,motion);
                        if(f==50 && grid.parent<0 && cell.rest.z<0 && cell.rest.y<grid.napeY)
                            backTip=std::max(backTip,motion);
                        if(f==50 && cell.rest.z>0 && point.rest.y<w.scalp_.min.y)
                            frontSweep=std::max(frontSweep,point.rest.z-point.posed.z);
                        if(f==50)rise=std::max(rise,point.posed.y-point.rest.y);
                    }
                    for(int i=0;i<grid.surfaceVertices;i+=3) {
                        const auto &a=grid.corners[grid.indices[i]],&b=grid.corners[grid.indices[i+1]],&c=grid.corners[grid.indices[i+2]];
                        auto error=[](const auto& u,const auto& v){return std::abs(Vector3Distance(u.posed,v.posed)-Vector3Distance(u.rest,v.rest));};
                        edgeError=std::max({edgeError,error(a,b),error(b,c),error(c,a)});
                        if(grid.cells[a.cell].rest.z>0 || a.posed.y>1.56f)continue;
                        auto center=Vector3Scale(Vector3Add(a.posed,Vector3Add(b.posed,c.posed)),1.f/3);
                        for(const auto& box:w.hairBody_)for(auto v:{a.posed,center})
                            penetration=std::max(penetration,depthInside(v,box));
                    }
                }
            }
            std::printf("Hair %d: front next row %.2f mm, fixed back %.3f mm, loose back %.1f mm, run lift %.1f mm, penetration %.2f mm, max voxel edge error %.5f mm, rest %.2f mm\n",
                        style,frontEdge*1000,backAnchor*1000,backTip*1000,rise*1000,penetration*1000,edgeError*1000,restError*1000);
            std::printf("   front swept back %.1f mm, scalp penetration %.2f mm\n",frontSweep*1000,scalpDepth*1000);
            valid &= scalpDepth<.002f && ((style<14 || style>16) || frontSweep>.01f);
            valid &= ((style<14 || style>16) || (backTip>.01f && rise>.003f));
            valid &= frontEdge>.0003f && backAnchor<.00002f && penetration<.004f && edgeError<.000005f && restError<.0002f;
        }
        UnloadModelAnimations(clips,count);w.Release();return valid;
    }
    static bool capeContinuity(Model& player) {
        Wardrobe wardrobe;
        wardrobe.Bind(player);
        Appearance look;
        std::vector<Matrix> skin(player.boneCount,MatrixIdentity());
        constexpr const char* motions[]{"Idle","Jump","Fall","Crouch","Idle"};
        for(int style=1;style<=3;++style) {
            std::vector<Vector3> reference;
            for(bool changeClip:{false,true}) {
                look[Part::Cape].style=0;
                wardrobe.Apply(player,look);
                look[Part::Cape].style=style;
                wardrobe.Apply(player,look);
                size_t index=0;
                for(int frame=0;frame<75;++frame) {
                    const float yaw=35.f*std::sin(frame*.09f);
                    const char* clip=changeClip?motions[frame/15]:"Idle";
                    wardrobe.Update(skin,1.f/75,frame/75.f,clip,0,yaw);
                    const auto& cloth=wardrobe.cloak_;
                    for(const auto* state:{&cloth.points_,&cloth.previous_}) {
                        for(auto point:*state) {
                            if(!changeClip) reference.push_back(point);
                            else if(!(Vector3Distance(point,reference[index])<.00001f)) {
                                std::printf("FAIL: cape %d changed trajectory on %s, frame %d\n",style,clip,frame);
                                wardrobe.Release();
                                return false;
                            }
                            ++index;
                        }
                    }
                }
            }
        }
        wardrobe.Release();
        std::puts("PASS: all three capes preserve positions and velocity history across clip changes");
        return true;
    }
    float hair=0,cloth=0;const char* clip="";
    static Matrix joint(Transform t) {
        return MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),QuaternionToMatrix(t.rotation)),
                              MatrixTranslate(t.translation.x,t.translation.y,t.translation.z));
    }
    // Check submitted triangles against the interior of the block body. The
    // collision shells also include the outfit and a margin for the cloth faces.
    static float depthInside(Vector3 p,const BodyBox& b) {
        auto d=Vector3Subtract(Vector3Transform(p,b.inverse),b.center);
        return std::min({b.extent.x-std::abs(d.x),b.extent.y-std::abs(d.y),b.extent.z-std::abs(d.z)});
    }
    void sample(Wardrobe& w) {
        for(const auto& grid:w.hairGrids_) if(grid.style==w.look_[Part::Hair].style) {
            for(const auto& corner:grid.corners) {
                const auto& cell=grid.cells[corner.cell];
                if(cell.rest.z>0 || corner.posed.y>w.scalp_.min.y+.06f || grid.band)continue;
                for(const auto& box:w.hairBody_)hair=std::max(hair,depthInside(corner.posed,box));
            }
        }
        auto& c=w.cloak_;
        for(int i=0;i<c.mesh_.triangleCount;++i) {
            auto t=c.mesh_.indices+3*i;
            auto a=c.points_[t[0]],b=c.points_[t[1]],d=c.points_[t[2]];
            for(auto point:{a,b,d,Vector3Scale(Vector3Add(Vector3Add(a,b),d),1.f/3)})
                for(const auto& body:w.body_) if(depthInside(point,body)>cloth) {
                    cloth=depthInside(point,body);if(cloth>.012f) std::printf("HIT cape %s tri %d box %td depth %.4f\n",clip,i,&body-w.body_.data(),cloth);
                }
        }
    }
};
bool CheckHairCells(Model& player,const char* file) {return ContactAudit::hairCells(player,file);}
bool CheckCapeContinuity(Model& player) {return ContactAudit::capeContinuity(player);}
bool CheckWornContacts(Model& model) {
    ContactAudit audit;
    int count=0;auto clips=LoadModelAnimations("assets/models/player.glb",&count);
    Wardrobe w;w.Bind(model);
    std::vector<Matrix> inverse(model.boneCount),skin(model.boneCount);
    for(int i=0;i<model.boneCount;++i) inverse[i]=MatrixInvert(ContactAudit::joint(model.bindPose[i]));
    int frames=0;
    for(int c=0;c<count;++c) {
        const auto& clip=clips[c];audit.clip=clip.name;Appearance look;
        look[Part::Hair].style=1+c%10;look[Part::Cape].style=1+c%3;
        look[Part::Shirt].style=3;w.Apply(model,look);
        for(int f=0;f<clip.frameCount;++f) {
            for(int i=0;i<model.boneCount;++i) skin[i]=MatrixMultiply(inverse[i],ContactAudit::joint(clip.framePoses[f][i]));
            float yaw=70*std::sin(frames*.08f);w.Update(skin,1.f/60,frames/60.f,clip.name,0,yaw);
            if(f%4==0 || f+1==clip.frameCount) audit.sample(w);
            ++frames;
        }
    }
    w.Release();UnloadModelAnimations(clips,count);
    std::printf("CONTACTS: %d clips, %d frames. Deepest sample inside expanded shell: hair %.2f mm, cape %.2f mm\n",
                count,frames,audit.hair*1000,audit.cloth*1000);
    return count>0 && audit.hair<.009f && audit.cloth<.012f;
}
