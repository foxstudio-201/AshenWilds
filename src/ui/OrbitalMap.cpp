#include "ui/TitleScreen.h"
#include "world/LunarOrbits.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

using namespace wilds;
namespace {
Texture2D globeIcon(const char* atlas){
    Image surface=LoadImage(atlas);
    if(!surface.data)return {};
    constexpr int size=96;
    Image icon=GenImageColor(size,size,BLANK);
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        float u=(2*x+1.f)/size-1.f,v=1.f-(2*y+1.f)/size;
        float rr=u*u+v*v;
        if(rr>=1.f)continue;
        float z=std::sqrt(1.f-rr);
        int tx=int((.5f+std::atan2(u,z)/(2*PI))*surface.width);
        int ty=int((.5f-std::asin(v)/PI)*surface.height);
        Color pixel=GetImageColor(surface,tx,ty);
        static_cast<Color*>(icon.data)[y*size+x]={pixel.r,pixel.g,pixel.b,
            static_cast<unsigned char>(255.f*std::min(1.f,(1.f-std::sqrt(rr))*size))};
    }
    Texture2D texture=LoadTextureFromImage(icon);
    GenTextureMipmaps(&texture);SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);
    UnloadImage(icon);UnloadImage(surface);
    return texture;
}

}
bool TitleScreen::InOrbitalChart() const{return realm_&&realm_->player.y>=eaturm::chartAltitude;}
Vector2 TitleScreen::MapPlayerFocus() const{
    const auto& p=realm_->player;
    if(!InOrbitalChart())return {p.x,p.z};
    const double day=realm_->OrbitalDay();
    auto up=eaturm::surfaceFrame(p.x,p.z,day).up;
    return eaturm::chartPoint(Vector3Add(eaturm::planetPosition(eaturm::home,day),Vector3Scale(up,eaturm::radius+p.y)));
}
void TitleScreen::DrawOrbitalMap(Rectangle box,Vector2 focus,float span,bool compact){
    if(!orbitalIcons_[0].id){
        for(size_t i=0;i<eaturm::planets.size();++i)orbitalIcons_[i]=globeIcon(eaturm::planets[i].texture);
        for(size_t i=0;i<eaturm::moons.size();++i)orbitalIcons_[eaturm::planets.size()+i]=globeIcon(eaturm::moons[i].texture);
    }
    const auto view=graphics_.Viewport();
    BeginScissorMode(int(view.x+box.x),int(view.y+box.y),int(std::ceil(box.width)),int(std::ceil(box.height)));
    DrawRectangleGradientV(int(box.x),int(box.y),int(box.width)+1,int(box.height)+1,{12,22,38,255},{6,12,24,255});
    const float px=box.width/span;
    auto project=[&](Vector2 p){return Vector2{box.x+box.width*.5f+(p.x-focus.x)*px,
        box.y+box.height*.5f+(p.y-focus.y)*px};};
    const int starCount=compact?42:185;
    for(int i=1;i<=starCount;++i){
        float x=box.x+box.width*((i*179%197)/197.f),y=box.y+box.height*((i*i*97+i*47)%389/389.f);
        DrawCircleV({x,y},compact?.65f:(i%9?.8f:1.35f),{126,157,185,static_cast<unsigned char>(70+i%110)});
    }
    const Color tracks[]={{184,117,89,255},{194,163,104,255},{139,183,202,255},
        {203,159,116,255},{125,205,205,255},{155,146,211,255}};
    const double day=realm_->OrbitalDay();
    const Vector3 home=eaturm::planetPosition(eaturm::home,day);
    const float font=std::clamp(box.height*.023f,13.f,19.f);
    auto path=[&](auto position,Color tint){
        Vector2 previous=position(0.);
        for(int k=1;k<=128;++k){
            const auto next=position(eaturm::tau*k/128.);
            DrawLineEx(previous,next,compact?.8f:1.25f,tint);
            previous=next;
        }
    };
    const Vector3 primary=eaturm::binaryPosition(0,day);
    auto globe=[&](size_t icon,Vector2 center,float r,Color edge,const char* label){
        if(center.x+r<box.x||center.x-r>box.x+box.width||center.y+r<box.y||center.y-r>box.y+box.height)return;
        DrawCircleV(center,r+1,edge);
        auto texture=orbitalIcons_[icon];
        if(texture.id){
            const bool satellite=icon>=eaturm::planets.size();
            const auto offset=satellite?eaturm::moonPosition(eaturm::moons[icon-eaturm::planets.size()],day):Vector3{};
            const auto pos=satellite?Vector3Add(home,offset):eaturm::planetPosition(icon,day);
            const auto lamp=Vector3Normalize(Vector3Subtract(primary,pos));
            const float direct=satellite?eaturm::solarTransmission(offset,Vector3Subtract(primary,home)):1.f;
            const int cells=r<8?4:12;
            rlSetTexture(texture.id);rlBegin(RL_QUADS);
            auto vertex=[&](int x,int y){
                const float u=float(x)/cells,v=float(y)/cells;
                const float nx=2*u-1,ny=1-2*v,nz=std::sqrt(std::max(0.f,1-nx*nx-ny*ny));
                const Vector3 normal{nx,.724f*ny+.69f*nz,-.69f*ny+.724f*nz};
                const auto light=static_cast<unsigned char>(255*(.22f+.78f*direct*std::clamp(Vector3DotProduct(normal,lamp),0.f,1.f)));
                rlColor4ub(light,light,light,255);rlTexCoord2f(u,v);rlVertex2f(center.x+nx*r,center.y-ny*r);
            };
            for(int y=0;y<cells;++y)for(int x=0;x<cells;++x){
                vertex(x,y);vertex(x,y+1);vertex(x+1,y+1);vertex(x+1,y);
            }
            rlEnd();rlSetTexture(0);
        }
        if(!compact&&label)DrawTextEx(nameFont_,label,{center.x+r+5,center.y-font*.5f},font,.30f,edge);
    };
    for(size_t i=0;i<eaturm::planets.size();++i){
        const auto& o=eaturm::planets[i];
        path([&](double a){return project(eaturm::chartPoint(Vector3Scale(eaturm::onOrbit(o,a),eaturm::orbitUnit)));},
            Fade(tracks[i],i==eaturm::home?.66f:.34f));
    }
    for(int i=0;i<2;++i){
        const auto at=project(eaturm::chartPoint(eaturm::binaryPosition(i,day)));
        const float r=std::max(compact?(i?1.7f:2.8f):(i?4.f:7.f),eaturm::starRadii[i]*px);
        const Color tint=i?Color{174,217,255,255}:Color{255,207,129,255};
        DrawCircleGradient(int(at.x),int(at.y),2.6f*r,Fade(tint,.78f),Fade(tint,0));
        DrawCircleV(at,r,tint);
    }
    for(size_t i=0;i<eaturm::planets.size();++i){
        const auto& planet=eaturm::planets[i];
        const float r=std::max(compact?1.7f:6.f,planet.size*eaturm::radius/eaturm::planets[eaturm::home].size*px);
        globe(i,project(eaturm::chartPoint(eaturm::planetPosition(i,day))),r,tracks[i],planet.name);
    }
    // Resolve the satellites in a local inset when the system scale puts both inside one icon.
    const bool inset=eaturm::moons.back().distance*px<40;
    if(!inset||!compact){
        const auto homeOnMap=project(eaturm::chartPoint(home));
        const Rectangle detail{box.x+14,box.y+box.height*.67f,std::min(230.f,box.width*.28f),box.height*.24f};
        const float localScale=inset?std::min(detail.width*.42f,detail.height*.49f)/eaturm::moons.back().distance:px;
        const Vector2 origin=inset?Vector2{detail.x+detail.width*.5f,detail.y+detail.height*.56f}:homeOnMap;
        auto local=[&](Vector3 v){return Vector2Add(origin,Vector2Scale(eaturm::chartPoint(v),localScale));};
        if(inset){
            DrawRectangleRec(detail,{12,25,40,244});DrawRectangleLinesEx(detail,1,{66,103,119,230});
            DrawTextEx(nameFont_,"Eaturm-12",{detail.x+8,detail.y+3},font,.3f,tracks[4]);
            globe(eaturm::home,origin,std::max(3.f,eaturm::radius*localScale),tracks[4],nullptr);
        }
        for(size_t i=0;i<eaturm::moons.size();++i){
            const auto& moon=eaturm::moons[i];
            const auto tint=i?Color{151,163,196,255}:Color{215,192,154,255};
            path([&](double a){return local(eaturm::orbitPoint(moon,a));},Fade(tint,.55f));
            globe(eaturm::planets.size()+i,local(eaturm::moonPosition(moon,day)),
                std::max(inset?(i?2.4f:4.f):5.f,moon.radius*localScale),tint,inset?nullptr:Tr(i?"Outer moon":"Inner moon"));
        }
    }
    Vector2 pilot=project(MapPlayerFocus());
    float dot=compact?2.4f:4.3f;
    DrawCircleV(pilot,dot+1.7f,{9,24,32,255});
    DrawCircleV(pilot,dot,{134,252,205,255});
    if(!compact){
        Vector2 end{pilot.x-15,pilot.y-23};
        DrawLineEx(pilot,end,1.3f,{124,209,178,255});
        DrawTextEx(nameFont_,name_.c_str(),{end.x-MeasureTextEx(nameFont_,name_.c_str(),font,.30f).x-3,end.y-font*.55f},
            font,.30f,{167,239,210,255});
    }
    EndScissorMode();
    BeginScissorMode(int(view.x),int(view.y),int(view.width),int(view.height));
}
