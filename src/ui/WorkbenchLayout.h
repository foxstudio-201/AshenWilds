#pragma once
#include "world/VoxelWorld.h"
#include "raylib.h"
#include <algorithm>

struct WorkbenchLayout {
    float scale;
    Rectangle bag, belt;

    WorkbenchLayout(float width,float height) : scale(std::min(width/1280.f,height/720.f)){
        bag={width-294*scale,(height-530*scale)/2,278*scale,530*scale};
        belt={(width-556*scale)/2,12*scale,556*scale,72*scale};
    }
    Rectangle box(Rectangle panel,float x,float y,float w,float h) const{
        return {panel.x+x*scale,panel.y+y*scale,w*scale,h*scale};
    }
    Rectangle title() const{return box(bag,24,14,180,32);}
    Rectangle close() const{return box(bag,226,13,34,34);}
    Rectangle recipes() const{return box(bag,23,59,232,37);}
    Rectangle slot(int index) const{
        using namespace wilds;
        if(index<BeltSlots)return box(belt,12.f+60*index,10,52,52);
        int n=index-BeltSlots, row=n/4, columns=std::min(4,PackSlots-4*row);
        float left=(278-(columns*52+(columns-1)*8))*.5f;
        return box(bag,left+60*(n%4),115.f+56*row,52,52);
    }
};
