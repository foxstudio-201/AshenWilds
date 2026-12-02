#include "render/MineralGlow.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace wilds {
void MineralGlowField::Stamp(const VoxelWorld& world,MineralGlowSource source,float radius){
    const Cell start{int(std::floor(source.x)),int(std::floor(source.y)),int(std::floor(source.z))};
    const Cell steps[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    std::array<bool,125> visited{};
    std::array<Cell,125> queue{};
    std::map<std::array<int,3>,int> masks;
    int tail=1;
    queue[0]=start;visited[62]=true;
    for(int head=0;head<tail;++head){
        Cell p=queue[head];
        masks[{p.x>>1,p.y>>1,p.z>>1}]|=1<<((p.x&1)+2*(p.y&1)+4*(p.z&1));
        for(Cell step:steps){
            Cell q{p.x+step.x,p.y+step.y,p.z+step.z};
            int i=q.x-start.x+2,j=q.y-start.y+2,k=q.z-start.z+2;
            if(i<0||i>4||j<0||j>4||k<0||k>4)continue;
            int index=i+5*j+25*k;
            if(visited[index])continue;
            visited[index]=true;
            float dx=std::max(std::abs(source.x-q.x-.5f)-.5f,0.f);
            float dy=std::max(std::abs(source.y-q.y-.5f)-.5f,0.f);
            float dz=std::max(std::abs(source.z-q.z-.5f)-.5f,0.f);
            if(dx*dx+dy*dy+dz*dz>=radius*radius)continue;
            auto block=world.Get(q.x,q.y,q.z);
            if(BlocksLight(block)&&!IsSlab(block)&&!IsStair(block))continue;
            queue[tail++]=q;
        }
    }
    if(tail==1&&radius==OreGlowRadius)return;
    for(auto& [bin,mask]:masks)
        bins_[bin].push_back({source.x,source.y,source.z,float((source.color<<8)|mask)});
}
void MineralGlowTexture::Clear(){
    if(texture.id)UnloadTexture(texture);
    texture={};extent={};
}
void MineralGlowTexture::Upload(const MineralGlowField& field){
    if(field.bins_.empty()){Clear();return;}
    int count=int(field.bins_.size()),header=0;
    extent={count,Ceiling,Bottom};
    std::vector<Vector4> data(count);
    for(auto& [bin,sources]:field.bins_){
        data[header++]={float(bin[0]),float(bin[1]),float(bin[2]),float(data.size())};
        extent[1]=std::min(extent[1],bin[1]);
        extent[2]=std::max(extent[2],bin[1]);
        data.insert(data.end(),sources.begin(),sources.end());
        data.back().w=-data.back().w;
    }
    int width=std::min(512,int(data.size())),height=(int(data.size())+width-1)/width;
    data.resize(size_t(width)*height);
    if(texture.id&&texture.width==width&&texture.height==height){UpdateTexture(texture,data.data());return;}
    if(texture.id)UnloadTexture(texture);
    Image image{data.data(),width,height,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
    texture=LoadTextureFromImage(image);
    SetTextureFilter(texture,TEXTURE_FILTER_POINT);
}
void MineralGlowTexture::Bind(Shader shader,bool dropped) const{
    int slot=dropped?9:8;
    int loc=GetShaderLocation(shader,dropped?"dropGlowExtent":"oreGlowExtent");
    if(loc<0)return;
    SetShaderValue(shader,loc,extent.data(),SHADER_UNIFORM_IVEC3);
    if(!texture.id)return;
    SetShaderValue(shader,GetShaderLocation(shader,dropped?"dropGlowMap":"oreGlowMap"),&slot,SHADER_UNIFORM_INT);
    rlActiveTextureSlot(slot);rlEnableTexture(texture.id);rlActiveTextureSlot(0);
}
}
