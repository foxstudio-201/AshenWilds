#include "world/Carvers263.h"
#include "mccuda/rng.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace wilds {
namespace {
using Random=mcc::LegacyRandom;
constexpr float pi=std::numbers::pi_v<float>;
struct Point {double x,y,z;};
struct Tunnel {float width,yaw,pitch;};
const auto& sineTable(){
    static const auto values=[]{
        std::array<float,65536> a;
        for(int i=0;i<65536;++i)a[i]=float(std::sin(i*(2.*std::numbers::pi/65536.)));
        return a;
    }();
    return values;
}
float trig(float angle,bool cosine=false){
    return sineTable()[int64_t(double(angle)*10430.378350470453+(cosine?16384.:0.))&65535];
}
float uniform(Random& r,float a,float b){return a+r.next_float()*(b-a);}
float width(Random& r,float unit){
    float first=r.next_float()*2.f*unit;
    return first+r.next_float()*unit;
}
float drift(Random& r){
    float a=r.next_float(),b=r.next_float();
    return (a-b)*r.next_float();
}
class Carver {
    int ox,oz;
    std::vector<uint8_t>& mask;
    void ellipsoid(Point p,double radius,double vertical,double floor,const float* canyon=nullptr){
        int x0=std::max(0,int(std::floor(p.x-radius))-ox-1),x1=std::min(15,int(std::floor(p.x+radius))-ox);
        int z0=std::max(0,int(std::floor(p.z-radius))-oz-1),z1=std::min(15,int(std::floor(p.z+radius))-oz);
        int y0=std::max(-63,int(std::floor(p.y-vertical))-1),y1=std::min(312,int(std::floor(p.y+vertical))+1);
        for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
            double dx=(ox+x+.5-p.x)/radius,dz=(oz+z+.5-p.z)/radius,h=dx*dx+dz*dz;
            if(h>=1.)continue;
            for(int y=y0+1;y<=y1;++y){
                double dy=(y-.5-p.y)/vertical;
                bool cut=canyon?h*canyon[y+63]+dy*dy/6.<1.:dy>floor&&dx*dx+dy*dy+dz*dz<1.;
                if(cut)mask[(y+64)*256+z*16+x]=1;
            }
        }
    }
    bool reachable(Point p,int steps,float w)const{
        double dx=p.x-(ox+8),dz=p.z-(oz+8),reach=(w+2.f)+16.f;
        return dx*dx+dz*dz-double(steps)*steps<=reach*reach;
    }
    void trail(Point p,Tunnel t,Random r,int first,int length,double horizontal,double vertical,double ratio,double floor,bool canyon){
        std::array<float,384> widths;
        int split=-1;bool steep=false;
        if(canyon){
            float w=1;
            for(size_t i=0;i<widths.size();++i){
                if(i==0||r.next_int(3)==0){float a=r.next_float();w=1.f+a*r.next_float();}
                widths[i]=w*w;
            }
        }else{split=r.next_int(length/2)+length/4;steep=r.next_int(6)==0;}
        float pitchDrift=0,yawDrift=0;
        for(int i=first;i<length;++i){
            double h=1.5+trig(pi*float(i)/float(length))*t.width;
            double v=h*ratio;
            if(canyon){h*=uniform(r,.75f,1.f);v*=uniform(r,.75f,1.f);}
            float pitchCos=trig(t.pitch,true);
            p.x+=trig(t.yaw,true)*pitchCos;p.y+=trig(t.pitch);p.z+=trig(t.yaw)*pitchCos;
            t.pitch*=steep?.92f:.7f;
            t.pitch+=pitchDrift*(canyon?.05f:.1f);t.yaw+=yawDrift*(canyon?.05f:.1f);
            pitchDrift*=canyon?.8f:.9f;yawDrift*=canyon?.5f:.75f;
            pitchDrift+=drift(r)*2.f;yawDrift+=drift(r)*4.f;
            if(i==split&&t.width>1.f){
                for(float side:{-1.f,1.f}){
                    Random branch(r.next_long());float w=.5f+r.next_float()*.5f;
                    trail(p,{w,t.yaw+side*(pi*.5f),t.pitch/3.f},branch,i,length,horizontal,vertical,1.,floor,false);
                }
                return;
            }
            if(r.next_int(4)==0)continue;
            if(!reachable(p,length-i,t.width))return;
            ellipsoid(p,h*horizontal,v*vertical,floor,canyon?widths.data():nullptr);
        }
    }
public:
    Carver(int cx,int cz,std::vector<uint8_t>& data):ox(cx*16),oz(cz*16),mask(data){}
    void carve(Random& r,int sx,int sz,int kind){
        bool canyon=kind==2;
        int count=canyon?1:r.next_int(r.next_int(r.next_int(15)+1)+1);
        for(int i=0;i<count;++i){
            Point p{double(sx*16+r.next_int(16)),double(canyon?10+r.next_int(58):-56+r.next_int(kind==0?237:104)),double(sz*16+r.next_int(16))};
            if(canyon){
                Tunnel t{};t.yaw=r.next_float()*(pi*2.f);t.pitch=uniform(r,-.125f,.125f);t.width=width(r,2.f);
                int length=int(112.f*uniform(r,.75f,1.f));
                trail(p,t,Random(r.next_long()),0,length,1.,1.,3.,0.,true);
                continue;
            }
            double h=uniform(r,.7f,1.4f),v=uniform(r,.8f,1.3f),floor=uniform(r,-1.f,-.4f);
            int tunnels=1;
            if(r.next_int(4)==0){
                double ratio=uniform(r,.1f,.9f),radius=1.5+(1.f+r.next_float()*6.f);
                ellipsoid({p.x+1.,p.y,p.z},radius,radius*ratio,floor);
                tunnels+=r.next_int(4);
            }
            for(int j=0;j<tunnels;++j){
                Tunnel t{};t.yaw=r.next_float()*(pi*2.f);t.pitch=(r.next_float()-.5f)/4.f;t.width=width(r,1.f);
                if(r.next_int(10)==0){float a=r.next_float();t.width*=a*r.next_float()*3.f+1.f;}
                int length=112-r.next_int(28);
                trail(p,t,Random(r.next_long()),0,length,h,v,1.,floor,false);
            }
        }
    }
};
}
std::vector<uint8_t> CarvingMask263(int64_t seed,int cx,int cz){
    std::vector<uint8_t> mask(384*256);
    Carver carver(cx,cz,mask);
    constexpr float chance[]={.15f,.07f,.01f};
    for(int kind=0;kind<3;++kind){
        uint64_t key=uint64_t(seed)+kind;
        Random origin{int64_t(key)};uint64_t xs=origin.next_long(),zs=origin.next_long();
        for(int x=cx-8;x<=cx+8;++x)for(int z=cz-8;z<=cz+8;++z){
            Random r{int64_t(uint64_t(x)*xs ^ uint64_t(z)*zs ^ key)};
            if(r.next_float()<=chance[kind])carver.carve(r,x,z,kind);
        }
    }
    return mask;
}
}
