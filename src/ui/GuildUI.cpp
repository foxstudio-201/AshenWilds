#include "ui/TitleScreen.h"
#include <algorithm>
#include <initializer_list>

namespace {
constexpr Color brass{219,183,126,255},cream{240,230,211,255};
void glyph(int icon,Rectangle box,Color c) {
    const float size=std::min(box.width,box.height),unit=size/24,stroke=std::max(1.25f,unit*1.55f);
    auto p=[&](float x,float y){return Vector2{box.x+(box.width-size)/2+x*unit,box.y+(box.height-size)/2+y*unit};};
    auto path=[&](std::initializer_list<Vector2> points){
        auto it=points.begin();auto prev=*it++;
        for(;it!=points.end();++it){DrawLineEx(p(prev.x,prev.y),p(it->x,it->y),stroke,c);prev=*it;}
    };
    auto ring=[&](float x,float y,float r){DrawRing(p(x,y),unit*r-stroke/2,unit*r+stroke/2,0,360,24,c);};
    switch(icon) {
    case 0: path({{3,16},{3,9},{7,4},{15,3},{21,8},{20,18},{16,13},{16,9},{12,12},{12,8},{6,14},{3,16}});break;
    case 1: path({{6,5},{12,3},{18,5},{19,14},{15,20},{11,21},{6,16},{6,5}});path({{8,10},{10,10}});path({{14,10},{17,10}});path({{10,16},{14,16}});break;
    case 2:path({{2,12},{6,8},{12,6},{18,8},{22,12},{18,16},{12,18},{6,16},{2,12}});ring(12,12,3);break;
    case 3:path({{11,4},{11,11},{7,16},{9,18},{13,17},{16,18},{18,16},{15,13}});break;
    case 4:path({{8,4},{3,7},{1,12},{5,14},{7,11},{7,21},{17,21},{17,11},{19,14},{23,12},{21,7},{16,4},{14,7},{10,7},{8,4}});break;
    case 5:path({{6,4},{18,4},{20,21},{14,21},{12,11},{10,21},{4,21},{6,4}});path({{6,7},{18,7}});break;
    case 6:path({{7,3},{17,3},{16,14},{21,16},{22,20},{3,20},{3,16},{7,13},{7,3}});path({{7,7},{16,7}});break;
    case 7:ring(6,12,4);ring(18,12,4);path({{10,11},{14,11}});break;
    case 8:path({{9,3},{15,3},{21,20},{16,19},{12,21},{8,19},{3,20},{9,3}});path({{9,4},{12,8},{15,4}});break;
    case static_cast<int>(Part::Ears):path({{6,10},{6,7},{9,4},{14,3},{18,5},{19,9},{18,13},{14,16},{12,20},{9,21},{7,20},{6,18}});path({{9,10},{10,8},{13,7},{15,9},{14,12},{11,13},{10,16}});break;
    case static_cast<int>(Part::Mouth):path({{2,12},{8,9},{12,10},{16,9},{22,12},{17,16},{13,17},{9,17},{5,15},{2,12},{9,13},{16,13},{22,12}});break;
    case static_cast<int>(Part::Brows):path({{2,12},{5,9},{10,10},{10,12},{5,11},{2,13}});path({{14,10},{19,9},{22,12},{22,13},{19,11},{14,12},{14,10}});break;
    case MaleIcon:ring(9,15,6);path({{13,11},{21,3},{15,3}});path({{21,3},{21,9}});break;
    case FemaleIcon:ring(12,8,5.5f);path({{12,14},{12,22}});path({{8,18},{16,18}});break;
    case LanguageIcon:ring(12,12,9);path({{12,3},{8,8},{8,16},{12,21},{16,16},{16,8},{12,3}});path({{3,12},{21,12}});break;
    default:path({{12,2},{21,10},{12,22},{3,10},{12,2}});path({{3,10},{21,10}});break;
    }
}
}
void TitleScreen::PanelSurface(Rectangle r) const {
    DrawRectangleRec(r,{25,34,37,255});
    if(uiWeave_.id) DrawTexturePro(uiWeave_,{0,0,r.width*.86f,r.height*.86f},r,{},0,WHITE);
    DrawRectangleGradientV(int(r.x),int(r.y),int(r.width),int(r.height),{11,19,23,50},{7,13,17,194});
    DrawRectangleLinesEx(r,1,{126,111,83,255});
    float d=Height()*.016f;
    for(int sx:{-1,1}) for(int sy:{-1,1}) {
        Vector2 v{sx<0?r.x+3:r.x+r.width-3,sy<0?r.y+3:r.y+r.height-3};
        DrawLineEx(v,{v.x-sx*d,v.y},1.6f,brass);DrawLineEx(v,{v.x,v.y-sy*d},1.6f,brass);
    }
}
void TitleScreen::IconButton(Rectangle r,int icon,const char* label,bool active,Color accent) const {
    const char* title=Tr(label);
    Color top=active?Color{90,75,52,255}:Color{44,55,58,255};
    Color bottom=active?Color{61,53,42,255}:Color{29,39,42,255};
    Color edge=active?brass:Color{81,89,85,255};
    if(accent.a && active) {
        top=ColorLerp({25,34,37,255},accent,.33f);
        bottom=ColorLerp({19,27,30,255},accent,.18f);
        edge=accent;
    }
    DrawRectangleGradientV(int(r.x),int(r.y),int(r.width),int(r.height),top,bottom);
    DrawRectangleLinesEx(r,active && accent.a?2.f:1.f,edge);
    float fs=std::min(Height()*.022f,r.height*.46f),symbol=std::min(r.height*.64f,r.width*.23f);
    float space=std::max(3.f,symbol*.3f);
    auto width=[&](){return MeasureTextEx(nameFont_,title,fs,.2f).x;};
    if(width()>r.width-symbol-space-8) fs*=std::max(1.f,r.width-symbol-space-8)/width();
    float x=r.x+(r.width-width()-symbol-space)*.5f;
    glyph(icon,{x,r.y+(r.height-symbol)*.5f,symbol,symbol},accent.a?accent:active?brass:Color{179,187,170,255});
    DrawTextEx(nameFont_,title,{x+symbol+space,r.y+(r.height-fs)*.5f},fs,.2f,cream);
    if(active && accent.a) {
        const float u=r.height*.085f;
        Vector2 p{r.x+r.width-5*u,r.y+r.height*.5f};
        DrawLineEx({p.x-u,p.y}, {p.x,p.y+u}, 2,accent);
        DrawLineEx({p.x,p.y+u}, {p.x+2*u,p.y-u}, 2,accent);
    }
}
