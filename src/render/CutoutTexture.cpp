#include "render/CutoutTexture.h"
#include "glad.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

Texture2D LoadBlockMipmaps(Image source,int tileSize){
    Color* pixels=LoadImageColors(source);
    int width=source.width,height=source.height,levels=1;
    std::vector<Color> mip(pixels,pixels+width*height),chain;
    UnloadImageColors(pixels);
    const int across=width/tileSize;
    std::vector<float> coverage(across*(height/tileSize));
    for(int side=tileSize;;side/=2){
        for(int z=0;z<height;z+=side)for(int x=0;x<width;x+=side){
            auto& target=coverage[(z/side)*across+x/side];
            std::array<int,256> histogram{};
            std::vector<int> edge;
            int base=z*width+x;
            for(int j=0;j<side;++j)for(int i=0;i<side;++i)++histogram[mip[base+j*width+i].a];
            if(histogram[255]==side*side||histogram[0]==side*side)continue;
            int count=0;for(int a=102;a<256;++a)count+=histogram[a];
            if(side==tileSize)target=float(count)/(side*side);
            else if(target>0&&target<1){
                int wanted=int(std::round(target*side*side)),threshold=255,total=0;
                while(threshold>1&&total+histogram[threshold]<wanted)total+=histogram[threshold--];
                float gain=std::clamp(103.f/threshold,.64f,2.6f);
                for(int j=0;j<side;++j)for(int i=0;i<side;++i){
                    auto& c=mip[base+j*width+i];c.a=static_cast<unsigned char>(std::min(255.f,c.a*gain));
                }
            }
            std::vector<unsigned char> filled(side*side);
            for(int j=0;j<side;++j)for(int i=0;i<side;++i)if(mip[base+j*width+i].a){
                filled[j*side+i]=1;edge.push_back(j*side+i);
            }
            for(size_t k=0;k<edge.size();++k){
                int i=edge[k]%side,j=edge[k]/side;Color pigment=mip[base+j*width+i];
                auto extend=[&](int u,int v){
                    if(u<0||v<0||u>=side||v>=side||filled[v*side+u])return;
                    filled[v*side+u]=1;edge.push_back(v*side+u);
                    mip[base+v*width+u]={pigment.r,pigment.g,pigment.b,0};
                };
                extend(i-1,j);extend(i+1,j);extend(i,j-1);extend(i,j+1);
            }
        }
        chain.insert(chain.end(),mip.begin(),mip.end());
        if(side==1)break;
        std::vector<Color> next(width/2*height/2);
        for(int y=0;y<height;y+=2)for(int x=0;x<width;x+=2){
            Color c=mip[y*width+x];int r=0,g=0,b=0,a=0;
            for(int j=0;j<2;++j)for(int i=0;i<2;++i){
                auto p=mip[(y+j)*width+x+i];r+=p.r*p.a;g+=p.g*p.a;b+=p.b*p.a;a+=p.a;
            }
            if(a){c.r=(r+a/2)/a;c.g=(g+a/2)/a;c.b=(b+a/2)/a;}
            c.a=(a+2)/4;next[(y/2)*(width/2)+x/2]=c;
        }
        width/=2;height/=2;++levels;mip.swap(next);
    }
    Image image{chain.data(),source.width,source.height,levels,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D tex=LoadTextureFromImage(image);
    glBindTexture(GL_TEXTURE_2D,tex.id);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,levels-1);glBindTexture(GL_TEXTURE_2D,0);
    return tex;
}
