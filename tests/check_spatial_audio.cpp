#include "core/SpatialAudio.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

int main(int argc,char** argv){
    if(argc!=2)return 2;
    SpatialAudio mixer;
    Camera3D camera{{0,0,0},{0,0,-1},{0,1,0},60,0};
    constexpr unsigned frames=4096;
    auto render=[&](Vector3 at,float width,float ears,bool headphones,uint32_t mask,unsigned n){
        mixer.Silence();mixer.Listen(camera,width,ears,headphones,1);
        if(!mixer.Emit(argv[1],at,16,1,1))throw std::runtime_error("could not decode test sound");
        std::vector<float> out(n*frames);mixer.Mix(out.data(),frames,mask);
        return out;
    };
    auto energy=[](const auto& pcm,int ch,int n){
        double e=0;for(size_t i=ch;i<pcm.size();i+=n)e+=pcm[i]*pcm[i];return e;
    };
    auto check=[](bool v,const char* msg){if(!v)throw std::runtime_error(msg);};
    auto right=render({3,0,-2},1,.85f,true,3,2);
    check(energy(right,1,2)>4*energy(right,0,2),"right ear source");
    auto onset=[](const auto& pcm,int ch){
        double peak=0;
        for(size_t i=ch;i<pcm.size();i+=2)peak=std::max(peak,double(std::abs(pcm[i])));
        for(size_t i=ch;i<pcm.size();i+=2)if(std::abs(pcm[i])>peak*.004)return i/2;
        return pcm.size();
    };
    check(onset(right,0)>onset(right,1),"contralateral ear delay");
    camera.target.z=1;
    auto turned=render({3,0,-2},1,.85f,true,3,2);
    check(energy(turned,0,2)>4*energy(turned,1,2),"turning camera exchanges ears");
    auto neutral=render({3,0,-2},0,1,true,3,2);
    check(energy(neutral,0,2)>0&&energy(neutral,0,2)==energy(neutral,1,2),"surround disabled");
    auto far=render({0,1,19},1,1,true,3,2);
    check(energy(far,0,2)+energy(far,1,2)==0,"out of range");
    camera.target.z=-1;
    auto back=render({3,0,3},1,0,false,0x3f,6);
    check(energy(back,5,6)>5*energy(back,1,6)&&energy(back,3,6)==0,"5.1 back right, LFE unoccupied");
    auto side=render({3,0,0},1,0,false,0x63f,8);
    check(energy(side,7,8)>4*energy(side,0,8),"7.1 side right");
    mixer.Silence();mixer.SetEnvironmentLevel(0);
    check(mixer.Emit(argv[1],{0,0,1},16,1,1,0,true),"environment clip");
    std::vector<float> muted(8*frames);mixer.Mix(muted.data(),frames,0x63f);
    check(std::all_of(muted.begin(),muted.end(),[](float v){return v==0;}),"environment bus mute");
    auto impact=render({3,0,0},1,0,false,0x63f,8);
    check(energy(impact,7,8)>0,"environment mute preserves gameplay effects");
    std::cout<<"PASS: left/right tracking, binaural delay, neutral output, distance, 5.1 and 7.1 speaker routing.\n";
}
