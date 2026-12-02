#include "render/Cloak.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>

Vector3 OutsideBody(Vector3 point,Vector3 outward,const std::vector<BodyBox>& body,bool upperOnly) {
    // Each hit advances monotonically along the same ray, so resolving an ear
    // against its skull or an arm against the chest cannot push a point back in.
    for(size_t pass=0;pass<body.size();++pass) {
        bool moved=false;
        for(const auto& b:body) {
            if(upperOnly && !b.upper) continue;
            auto p=Vector3Subtract(Vector3Transform(point,b.inverse),b.center);
            if(std::abs(p.x)>=b.extent.x || std::abs(p.y)>=b.extent.y || std::abs(p.z)>=b.extent.z) continue;
            Matrix rotation=b.inverse;rotation.m12=rotation.m13=rotation.m14=0;
            auto d=Vector3Transform(outward,rotation);
            auto exit=[](float v,float size,float dv) {return std::abs(dv)<1e-6f?1e6f:(std::copysign(size,dv)-v)/dv;};
            float t=std::min({exit(p.x,b.extent.x,d.x),exit(p.y,b.extent.y,d.y),exit(p.z,b.extent.z,d.z)});
            point=Vector3Add(point,Vector3Scale(outward,t+.001f));moved=true;
        }
        if(!moved) break;
    }
    return point;
}
void Cloak::Release() {
    if(mesh_.vaoId) UnloadMesh(mesh_);
    if(material_.maps) UnloadMaterial(material_);
    mesh_={};material_={};style_=0;
}
void Cloak::Configure(int style) {
    if(style_==style) return;
    Release();
    style_=style;reset_=true;remainder_=0;links_.clear();
    if(!style) return;
    mesh_.vertexCount=count;
    mesh_.vertices=static_cast<float*>(MemAlloc(count*3*sizeof(float)));
    mesh_.normals=static_cast<float*>(MemAlloc(count*3*sizeof(float)));
    mesh_.texcoords=static_cast<float*>(MemAlloc(count*2*sizeof(float)));
    mesh_.colors=static_cast<unsigned char*>(MemAlloc(count*4));
    std::vector<unsigned short> indices;
    for(int y=0;y<rows;++y) for(int x=0;x<cols;++x) {
        const int i=y*cols+x;
        const float u=static_cast<float>(x)/(cols-1),v=static_cast<float>(y)/(rows-1);
        reinterpret_cast<Vector2*>(mesh_.texcoords)[i]={1-u,v};
        const float length=style==1 ? .52f : .97f;
        rest_[i]={(u-.5f)*(.37f+v*.21f),1.352f-v*length+.027f*v*v*std::abs(2*u-1),
                 -.174f-v*.135f-.022f*std::sin(u*5*PI)*v-.018f*(1-std::abs(2*u-1))};
        reinterpret_cast<Vector3*>(mesh_.vertices)[i]=rest_[i];
        reinterpret_cast<Vector3*>(mesh_.normals)[i]={0,0,-1};
        auto k=static_cast<unsigned char>(216+24*(.5f+.5f*std::cos(u*5*PI)));
        Color color{k,k,k,255};
        if(y==rows-2 || x==0 || x==cols-1) color={240,208,153,255};
        reinterpret_cast<Color*>(mesh_.colors)[i]=color;
        if(x<cols-1 && y<rows-1 && !(style==3 && y>=7 && x==cols/2-1)) {
            for(int j:{i,i+1,i+cols,i+1,i+cols+1,i+cols}) indices.push_back(static_cast<unsigned short>(j));
        }
        auto link=[&](int horizontal,int vertical) {
            const int xx=x+horizontal,yy=y+vertical;
            if(xx<0 || xx>=cols || yy<0 || yy>=rows) return;
            if(style==3 && std::max(y,yy)>=8 && (x<cols/2)!=(xx<cols/2)) return;
            links_.push_back({i,yy*cols+xx,0});
        };
        link(1,0);link(0,1);link(1,1);link(-1,1);link(2,0);link(0,2);
    }
    for(auto& l:links_) l.length=Vector3Distance(rest_[l.a],rest_[l.b]);
    mesh_.triangleCount=static_cast<int>(indices.size()/3);
    mesh_.indices=static_cast<unsigned short*>(MemAlloc(static_cast<unsigned>(indices.size()*sizeof(unsigned short))));
    std::memcpy(mesh_.indices,indices.data(),indices.size()*sizeof(unsigned short));
    UploadMesh(&mesh_,true); material_=LoadMaterialDefault();
}

void Cloak::Step(float dt,float time,Matrix shoulder,Vector3 wind,float floor,const std::vector<BodyBox>& body) {
    if(!style_) return;
    const Matrix toSpine=MatrixInvert(shoulder);
    const Vector3 back=Vector3Normalize({-shoulder.m8,-shoulder.m9,-shoulder.m10});
    auto anchor=[&](Vector3 p){return OutsideBody(p,back,body,false);};
    if(reset_) {
        for(int i=0;i<count;++i) previous_[i]=points_[i]=Vector3Transform(rest_[i],shoulder);
        previousShoulder_=shoulder;reset_=false;
    }
    constexpr float h=1.f/120;
    remainder_+=std::clamp(dt,0.f,.075f);
    int steps=static_cast<int>(remainder_/h);
    remainder_-=steps*h;
    for(int sub=0;sub<steps;++sub) {
        float blend=static_cast<float>(sub+1)/steps;
        for(int i=0;i<cols;++i) points_[i]=anchor(Vector3Lerp(Vector3Transform(rest_[i],previousShoulder_),
                                                        Vector3Transform(rest_[i],shoulder),blend));
        for(int i=cols;i<count;++i) {
            Vector3 p=points_[i],v=Vector3Scale(Vector3Subtract(p,previous_[i]),.986f);
            previous_[i]=p;
            const float gust=std::sin(time*1.9f+3*p.y)+.35f*std::sin(time*3.1f+8*p.x);
            Vector3 force=Vector3Add(wind,{1.35f*gust,-9.81f,-.8f});
            points_[i]=Vector3Add(Vector3Add(p,v),Vector3Scale(force,h*h));
        }
        for(int pass=0;pass<7;++pass) {
            for(const auto& l:links_) {
                if(l.a<cols && l.b<cols) continue;
                Vector3 delta=Vector3Subtract(points_[l.b],points_[l.a]);
                const float len=Vector3Length(delta);
                if(len<1e-6f) continue;
                float weight=(l.a<cols || l.b<cols) ? 1.f : .5f;
                Vector3 correction=Vector3Scale(delta,(len-l.length)*weight/len);
                if(l.a>=cols) points_[l.a]=Vector3Add(points_[l.a],correction);
                if(l.b>=cols) points_[l.b]=Vector3Subtract(points_[l.b],correction);
            }
            for(int i=cols;i<count;++i) {
                auto& p=points_[i];
                // Keep cloth on the back side when a shoulder turns through it.
                auto local=Vector3Transform(p,toSpine);
                if(local.y>.91f && std::abs(local.x)<.24f && local.z>-.153f) {
                    local.z=-.153f;p=Vector3Transform(local,shoulder);
                }
                p=OutsideBody(p,back,body,false);
                p.y=std::max(p.y,floor+.012f);
            }
        }
    }
    // Even between solver ticks a new animated pose can move into the cloth.
    for(int i=0;i<cols;++i) points_[i]=anchor(Vector3Transform(rest_[i],shoulder));
    for(int i=cols;i<count;++i) {
        auto before=points_[i];
        points_[i]=OutsideBody(points_[i],back,body,false);
        previous_[i]=Vector3Add(previous_[i],Vector3Subtract(points_[i],before));
    }
    // Long, flat triangles can cut a wrist or knee even with all corners clear.
    // Project their centres and share the correction among the unpinned nodes.
    for(int pass=0;pass<3;++pass) {
        bool hit=false;
        for(int tri=0;tri<mesh_.triangleCount;++tri) {
            const auto* ids=mesh_.indices+tri*3;
            Vector3 center=Vector3Scale(Vector3Add(Vector3Add(points_[ids[0]],points_[ids[1]]),points_[ids[2]]),1.f/3);
            Vector3 correction=Vector3Subtract(OutsideBody(center,back,body,false),center);
            if(Vector3LengthSqr(correction)<1e-10f) continue;
            int freeCount=int(ids[0]>=cols)+int(ids[1]>=cols)+int(ids[2]>=cols);
            correction=Vector3Scale(correction,3.f/freeCount);
            for(int j=0;j<3;++j) if(ids[j]>=cols) {
                auto index=ids[j];auto before=points_[index];
                points_[index]=OutsideBody(Vector3Add(before,correction),back,body,false);
                previous_[index]=Vector3Add(previous_[index],Vector3Subtract(points_[index],before));
            }
            hit=true;
        }
        if(!hit) break;
    }
    if(steps) previousShoulder_=shoulder;
    auto* normals=reinterpret_cast<Vector3*>(mesh_.normals);
    std::fill_n(normals,count,Vector3{});
    for(int i=0;i<mesh_.triangleCount*3;i+=3) {
        auto* f=mesh_.indices+i;
        Vector3 n=Vector3CrossProduct(Vector3Subtract(points_[f[1]],points_[f[0]]),Vector3Subtract(points_[f[2]],points_[f[0]]));
        for(int j=0;j<3;++j) normals[f[j]]=Vector3Add(normals[f[j]],n);
    }
    for(int i=0;i<count;++i) normals[i]=Vector3Normalize(normals[i]);
    UpdateMeshBuffer(mesh_,0,points_.data(),count*3*sizeof(float),0);
    UpdateMeshBuffer(mesh_,2,normals,count*3*sizeof(float),0);
}
void Cloak::Draw(Shader shader,Texture2D print,Matrix world,MovingMeshes* capture) const {
    if(!style_) return;
    Material mat=material_; mat.shader=shader;
    MaterialMap maps[12]{};
    std::copy_n(mat.maps,12,maps);mat.maps=maps;
    mat.maps[MATERIAL_MAP_ALBEDO].color=WHITE;
    mat.maps[MATERIAL_MAP_ALBEDO].texture=print;
    if(capture)capture->push_back({&mesh_,world});
    rlDisableBackfaceCulling();DrawMesh(mesh_,mat,world);rlEnableBackfaceCulling();
}
