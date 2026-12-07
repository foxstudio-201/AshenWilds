#include "render/Wardrobe.h"
#include "raymath.h"
#include "rlgl.h"
#include <array>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

// A fixed bind pose and camera isolate secondary motion from model rotation.
// Wardrobe draws back in model space for both trials, so a rigid part would
// produce identical pixels even during the turn.
bool CheckWornContacts(Model& player);
bool CheckHairCells(Model& player,const char* file);
bool CheckCapeContinuity(Model& player);
int main(int argc,char** argv) {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);InitWindow(224,224,"Turn physics test");
    const bool capeOnly=argc>1 && std::string_view(argv[1])=="--cape-continuity";
    const bool hairOnly=argc>1 && std::string_view(argv[1])=="--hair-cells";
    Model player=LoadModel((capeOnly||hairOnly) && argc>2?argv[2]:"assets/models/player.glb");
    if(hairOnly) {
        bool valid=CheckHairCells(player,argc>2?argv[2]:"assets/models/player.glb");
        UnloadModel(player);CloseWindow();return valid?0:1;
    }
    const bool continuous=CheckCapeContinuity(player);
    if(capeOnly || !continuous) {UnloadModel(player);CloseWindow();return continuous?0:1;}
    RenderTexture2D target=LoadRenderTexture(224,224);
    Shader shader{rlGetShaderIdDefault(),rlGetShaderLocsDefault()};
    std::vector<Matrix> skin(player.boneCount,MatrixIdentity());
    for(Part part:{Part::Hair,Part::Cape}) {
        int styles=static_cast<int>(OptionsFor(part).styles.size());
        for(int style=1;style<styles;++style) {
            using Frame=std::vector<Color>;
            auto simulate=[&](bool turning) {
                Wardrobe wardrobe;wardrobe.Bind(player);Appearance a;a[part].style=style;wardrobe.Apply(player,a);
                std::array<Frame,2> shots;
                Vector3 center=part==Part::Hair ? Vector3{0,1.70f,0} : Vector3{0,.90f,0};
                Camera3D camera{Vector3Add(center,part==Part::Hair?Vector3{.75f,.08f,1.7f}:Vector3{-.45f,.0f,-1.8f}),
                                center,{0,1,0},part==Part::Hair?.67f:1.24f,CAMERA_ORTHOGRAPHIC};
                for(int i=0;i<=306;++i) {
                    float yaw=turning ? 75.f*std::clamp((i-120)/5.f,0.f,1.f) : 75.f;
                    wardrobe.Update(skin,1.f/60,i/60.f,"Idle",0,yaw);
                    if(i!=125 && i!=306) continue;
                    BeginTextureMode(target);ClearBackground(BLACK);BeginMode3D(camera);
                    wardrobe.Draw(shader,MatrixIdentity());EndMode3D();EndTextureMode();
                    Image im=LoadImageFromTexture(target.texture);Color* pixels=LoadImageColors(im);
                    shots[i==125?0:1].assign(pixels,pixels+im.width*im.height);
                    UnloadImageColors(pixels);UnloadImage(im);
                }
                wardrobe.Release();return shots;
            };
            auto still=simulate(false),turn=simulate(true);
            auto difference=[&](int i) {
                int changed=0;
                for(size_t v=0;v<still[i].size();++v) {
                    auto a=still[i][v],b=turn[i][v];
                    if(std::max({std::abs(a.r-b.r),std::abs(a.g-b.g),std::abs(a.b-b.b)})>5) ++changed;
                }
                return changed;
            };
            int moving=difference(0),rest=difference(1);
            std::printf("%s %d: %d changed pixels on turn, %d after settling\n",OptionsFor(part).name,style,moving,rest);
            if(moving<35 || (part==Part::Hair && rest>moving/3)) return 1;
        }
    }
    bool valid=CheckWornContacts(player);
    UnloadRenderTexture(target);UnloadModel(player);CloseWindow();return valid?0:1;
}
