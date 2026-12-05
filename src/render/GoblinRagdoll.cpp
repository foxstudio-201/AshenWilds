#include "render/GoblinRagdoll.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace wilds {
namespace {
constexpr float step=1.f/90;
Vector3 translation(Matrix m){return {m.m12,m.m13,m.m14};}
}
Matrix GoblinRagdoll::FrameMatrix(Frame f) const{
    Vector3 p=particles_[f.root].position;
    auto y=Vector3Normalize(Vector3Subtract(particles_[f.tip].position,p));
    auto z=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(particles_[f.side].position,p),y));
    auto x=Vector3CrossProduct(y,z);
    Matrix m=MatrixIdentity();
    m.m0=x.x;m.m1=x.y;m.m2=x.z;m.m4=y.x;m.m5=y.y;m.m6=y.z;
    m.m8=z.x;m.m9=z.y;m.m10=z.z;m.m12=p.x;m.m13=p.y;m.m14=p.z;return m;
}
void GoblinRagdoll::Begin(const GoblinCorpse& corpse,const std::vector<GoblinBone>& bones,const GoblinPose& start){
    origin_={corpse.pose.x,corpse.pose.y,corpse.pose.z};
    auto local=start;
    std::map<std::string,int> bone,particle,frame;
    auto add=[&](Vector3 p,float r){
        float kick=.35f+1.65f*std::max(0.f,p.y);
        Vector3 v{corpse.kickX*kick,.24f,corpse.kickZ*kick};
        particles_.push_back({p,Vector3Subtract(p,Vector3Scale(v,step)),r});
        return int(particles_.size())-1;
    };
    for(int i=0;i<int(bones.size());++i){
        local[i].m12-=origin_.x;local[i].m13-=origin_.y;local[i].m14-=origin_.z;
        bone[bones[i].name]=i;
    }
    auto joint=[&](const std::string& name,float radius){
        auto [it,fresh]=particle.try_emplace(name);
        if(fresh)it->second=add(translation(local[bone.at(name)]),radius);
        return it->second;
    };
    auto link=[&](int a,int b){
        float d=Vector3Distance(particles_[a].position,particles_[b].position);
        links_.push_back({a,b,d,d});
    };
    int hip=joint("pelvis",.15f),neck=joint("neck",.09f),shoulder=joint("upper_arm.L",.086f);
    std::array<int,6> torso={hip,neck,shoulder,joint("upper_arm.R",.086f),joint("thigh.L",.10f),joint("thigh.R",.10f)};
    for(size_t i=0;i<torso.size();++i)for(size_t j=0;j<i;++j)link(torso[i],torso[j]);
    frames_.push_back({hip,neck,shoulder,-1,{}});
    auto segment=[&](std::string name,std::string child,float radius,int parent){
        int i=bone.at(name),root=joint(name,radius);
        int tip=child.empty()?add(Vector3Transform({0,bones[i].length,0},local[i]),radius):joint(child,radius);
        float width=name=="head"?.16f:.074f;
        int side=add(Vector3Transform({width,bones[i].length*.44f,0},local[i]),radius*.72f);
        link(root,tip);link(tip,side);link(root,side);
        auto socket=Vector3Transform(particles_[root].position,MatrixInvert(FrameMatrix(frames_[parent])));
        frame[name]=int(frames_.size());frames_.push_back({root,tip,side,parent,socket});
        return frame[name];
    };
    int neckFrame=segment("neck","head",.095f,0);segment("head","",.145f,neckFrame);
    for(std::string s:{".L",".R"}){
        int upper=segment("upper_arm"+s,"forearm"+s,.066f,0);
        int lower=segment("forearm"+s,"hand"+s,.062f,upper);
        segment("hand"+s,"",.070f,lower);
        int thigh=segment("thigh"+s,"shin"+s,.086f,0);
        int shin=segment("shin"+s,"foot"+s,.074f,thigh);
        segment("foot"+s,"",.071f,shin);
    }
    auto limitBend=[&](const std::string& parent,const std::string& child,float minReach){
        Frame a=frames_[frame.at(parent)],b=frames_[frame.at(child)];
        auto distance=[&](int i,int j){return Vector3Distance(particles_[i].position,particles_[j].position);};
        float reach=distance(a.root,a.tip)+distance(b.root,b.tip);
        links_.push_back({a.root,b.tip,std::min(reach*minReach,distance(a.root,b.tip)),reach});
        float span=distance(a.side,b.side);
        links_.push_back({a.side,b.side,span*.48f,span+.10f});
    };
    limitBend("neck","head",.85f);
    for(std::string s:{".L",".R"}){
        limitBend("upper_arm"+s,"forearm"+s,.30f);limitBend("forearm"+s,"hand"+s,.68f);
        limitBend("thigh"+s,"shin"+s,.44f);limitBend("shin"+s,"foot"+s,.60f);
    }
    for(int a=0;a<int(particles_.size());++a)for(int b=0;b<a;++b){
        float minDistance=std::min(particles_[a].radius+particles_[b].radius,
            Vector3Distance(particles_[a].position,particles_[b].position)*.82f);
        if(minDistance>.035f)separation_.push_back({a,b,minDistance,10000});
    }
    for(int i=0;i<int(bones.size());++i){
        auto name=bones[i].name;
        if(name.starts_with("ear.")||name.starts_with("brow.")||name=="jaw")name="head";
        if(name=="grip")name="hand.R";
        int f=frame.contains(name)?frame.at(name):0;
        owner_.push_back(f);
        bindings_.push_back(MatrixMultiply(local[i],MatrixInvert(FrameMatrix(frames_[f]))));
    }
    pose=start;
}
void GoblinRagdoll::BeginRig(Vector3 origin,Vector3 velocity,const std::vector<RigJoint>& joints,const std::vector<Matrix>& worldPose,float scale){
    origin_=origin;
    pose=worldPose;
    auto local=worldPose;
    for(auto& m:local){m.m12-=origin.x;m.m13-=origin.y;m.m14-=origin.z;}
    auto add=[&](Vector3 p,float radius){
        auto angular=Vector3CrossProduct({.18f,.08f,-.31f},p);
        auto last=Vector3Subtract(p,Vector3Scale(Vector3Add(velocity,angular),step));
        particles_.push_back({p,last,radius});
        return int(particles_.size())-1;
    };
    auto constrain=[&](int a,int b,float compliance=0.f){
        float distance=Vector3Distance(particles_[a].position,particles_[b].position);
        links_.push_back({a,b,distance*(1-compliance),distance*(1+compliance)});
    };
    std::vector<bool> hasChild(joints.size());
    for(auto& joint:joints)if(joint.parent>=0)hasChild[joint.parent]=true;
    for(int i=0;i<int(joints.size());++i){
        const auto& joint=joints[i];auto root=translation(local[i]);
        int parent=joint.parent<0?-1:owner_[joint.parent];
        int owner=parent;
        bool independent=parent<0||((hasChild[i]||joint.radius>.34f)&&
            Vector3Distance(root,particles_[frames_[parent].root].position)>.23f*scale);
        if(independent){
            auto end=Vector3Transform(joint.center,local[i]);
            if(Vector3Distance(root,end)<.18f*scale){
                for(int j=i+1;j<int(joints.size());++j)if(joints[j].parent==i){
                    auto child=translation(local[j]);
                    if(Vector3DistanceSqr(root,child)>Vector3DistanceSqr(root,end))end=child;
                }
            }
            auto axis=Vector3Subtract(end,root);
            if(Vector3LengthSqr(axis)<.02f*scale*scale)axis={0,.27f*scale,0};
            float length=Vector3Length(axis);
            auto lateral=Vector3Scale(Vector3Normalize(Vector3Perpendicular(axis)),std::clamp(length*.4f,.09f*scale,.45f*scale));
            float r=std::clamp(joint.radius*.30f,.055f,.40f)*scale;
            int a=add(root,r),b=add(Vector3Add(root,axis),r),c=add(Vector3Add(Vector3Add(root,Vector3Scale(axis,.35f)),lateral),r*.75f);
            constrain(a,b);constrain(a,c);constrain(b,c);
            Vector3 socket{};
            if(parent>=0){
                auto f=frames_[parent];
                socket=Vector3Transform(root,MatrixInvert(FrameMatrix(f)));
                constrain(f.root,a);constrain(f.tip,a);constrain(f.side,a);
                constrain(f.side,c,.28f);constrain(f.tip,b,.34f);
            }
            owner=int(frames_.size());frames_.push_back({a,b,c,parent,socket});
        }
        owner_.push_back(owner);
        bindings_.push_back(MatrixMultiply(local[i],MatrixInvert(FrameMatrix(frames_[owner]))));
    }
    for(size_t a=0;a<frames_.size();++a)for(size_t b=0;b<a;++b){
        auto fa=frames_[a],fb=frames_[b];
        if(fa.parent==int(b)||fb.parent==int(a))continue;
        for(int ia:{fa.root,fa.tip})for(int ib:{fb.root,fb.tip}){
            float distance=Vector3Distance(particles_[ia].position,particles_[ib].position);
            float limit=std::min(distance*.94f,particles_[ia].radius+particles_[ib].radius);
            if(limit>.035f*scale)separation_.push_back({ia,ib,limit,10000});
        }
    }
}
GoblinRagdoll::ContactSphere GoblinRagdoll::Core() const{
    float radius=0;
    for(const auto& p:particles_)radius=std::max(radius,p.radius);
    return {Vector3Add(origin_,particles_[frames_.front().root].position),1.55f*radius,this};
}
void GoblinRagdoll::AddContacts(Contacts& contacts) const{
    if(sinking_||frames_.empty())return;
    contacts.cores.push_back(Core());
    for(auto& p:particles_){
        Vector3 v=Vector3Add(origin_,p.position);
        // Store each sphere in the cells its surface actually reaches.
        for(int x=int(std::floor(v.x-p.radius));x<=int(std::floor(v.x+p.radius));++x)
        for(int y=int(std::floor(v.y-p.radius));y<=int(std::floor(v.y+p.radius));++y)
        for(int z=int(std::floor(v.z-p.radius));z<=int(std::floor(v.z+p.radius));++z)
            contacts.cells[{x,y,z}].push_back({v,p.radius,this});
    }
}
void GoblinRagdoll::Update(const VoxelWorld& world,float age,float restTime,float sinkDepth,const Contacts* others){
    sinking_=age>restTime;
    float until=std::min(age,restTime);
    std::map<std::array<int,3>,Block> terrain;
    auto collide=[&](Particle& node){
        Vector3 p=Vector3Add(origin_,node.position),old=p;
        float r=node.radius;
        for(int x=int(std::floor(old.x-r));x<=int(std::floor(old.x+r));++x)
        for(int z=int(std::floor(old.z-r));z<=int(std::floor(old.z+r));++z)
        for(int y=int(std::floor(old.y-r));y<=int(std::floor(old.y+r));++y){
            auto [it,fresh]=terrain.try_emplace({x,y,z});
            if(fresh)it->second=world.BodyMaterial(x,y,z);
            auto block=it->second;
            if(!IsSolid(block))continue;
            int divisions=IsStair(block)?2:1;float size=1.f/divisions;
            for(int i=0;i<divisions;++i)for(int j=0;j<divisions;++j){
                float u=(i+.5f)*size,v=(j+.5f)*size;
                Vector3 lo{x+i*size,y+BlockBottom(block,u,v),z+j*size},hi{lo.x+size,y+BlockSurface(block,u,v),lo.z+size};
                Vector3 closest=Vector3Clamp(p,lo,hi),d=Vector3Subtract(p,closest);
                float length=Vector3Length(d);
                if(length>=r)continue;
                if(length>.00001f)p=Vector3Add(p,Vector3Scale(d,(r-length)/length));
                else{
                    std::array<float,6> gaps={hi.y-p.y,p.y-lo.y,hi.x-p.x,p.x-lo.x,hi.z-p.z,p.z-lo.z};
                    switch(std::min_element(gaps.begin(),gaps.end())-gaps.begin()){
                        case 0:p.y=hi.y+r;break;case 1:p.y=lo.y-r;break;
                        case 2:p.x=hi.x+r;break;case 3:p.x=lo.x-r;break;
                        case 4:p.z=hi.z+r;break;default:p.z=lo.z-r;
                    }
                }
            }
        }
        if(others&&!others->cells.empty()){
            std::array<int,3> cell{int(std::floor(p.x)),int(std::floor(p.y)),int(std::floor(p.z))};
            // Probe the sphere at its centre and its six extremities, including small gaps at cell boundaries.
            constexpr int offset[][3]={{0,0,0},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            for(const auto& o:offset){
                std::array<int,3> bin{int(std::floor(p.x+o[0]*r)),int(std::floor(p.y+o[1]*r)),int(std::floor(p.z+o[2]*r))};
                if(bin==cell&&(o[0]||o[1]||o[2]))continue;
                auto found=others->cells.find(bin);if(found==others->cells.end())continue;
                for(auto& obstacle:found->second){
                    if(obstacle.owner==this)continue;
                    Vector3 axis=Vector3Subtract(p,obstacle.position);
                    float sq=Vector3LengthSqr(axis),min=r+obstacle.radius;
                    if(sq>=min*min)continue;
                    float length=std::sqrt(sq);
                    axis=length>.0001f?Vector3Scale(axis,1.f/length):Vector3{std::less<const GoblinRagdoll*>{}(this,obstacle.owner)?1.f:-1.f,0,0};
                    p=Vector3Add(p,Vector3Scale(axis,.45f*(min-length)));
                }
            }
        }
        if(p.y>old.y+.00005f){node.previous.x=std::lerp(node.previous.x,node.position.x,.26f);node.previous.z=std::lerp(node.previous.z,node.position.z,.26f);}
        node.position=Vector3Add(node.position,Vector3Subtract(p,old));
    };
    auto solve=[&](const Link& link){
        auto& a=particles_[link.a].position;auto& b=particles_[link.b].position;
        auto d=Vector3Subtract(b,a);float sq=Vector3LengthSqr(d);
        if(sq<1e-10f||(sq>=link.low*link.low&&sq<=link.high*link.high))return;
        float len=std::sqrt(sq);
        auto delta=Vector3Scale(d,.5f*(len-std::clamp(len,link.low,link.high))/len);
        a=Vector3Add(a,delta);b=Vector3Subtract(b,delta);
    };
    while(simulated_+step<=until+.00001f){
        simulated_+=step;
        for(auto& p:particles_){
            Vector3 v=Vector3Scale(Vector3Subtract(p.position,p.previous),.993f);
            p.previous=p.position;p.position=Vector3Add(p.position,v);p.position.y-=16.f*step*step;
        }
        if(others&&!frames_.empty()){
            auto core=Core();
            for(const auto& other:others->cores){
                if(other.owner==this)continue;
                auto axis=Vector3Subtract(core.position,other.position);
                float span=core.radius+other.radius;
                if(std::abs(axis.y)>=span)continue;
                float width=std::sqrt(span*span-axis.y*axis.y),length=std::hypot(axis.x,axis.z);
                if(length>=width)continue;
                Vector3 normal=length>.001f?Vector3{axis.x/length,0,axis.z/length}:
                    Vector3{std::less<const GoblinRagdoll*>{}(this,other.owner)?1.f:-1.f,0,0};
                auto shift=Vector3Scale(normal,std::min(.065f,(width-length)*.42f));
                core.position=Vector3Add(core.position,shift);
                for(auto& p:particles_){
                    p.position=Vector3Add(p.position,shift);
                    p.previous=Vector3Add(p.previous,shift);
                }
            }
        }
        for(int k=0;k<8;++k){
            if(k%2==0)for(const auto& l:separation_)solve(l);
            for(const auto& l:links_)solve(l);
            if(k==3||k==7)for(auto& p:particles_)collide(p);
        }
    }
    float t=std::clamp((age-restTime)/GoblinCorpse::SinkTime,0.f,1.f);
    Matrix base=MatrixTranslate(origin_.x,origin_.y-sinkDepth*t*t*(3-2*t),origin_.z);
    std::vector<Matrix> changes;
    for(auto f:frames_){
        auto m=MatrixMultiply(FrameMatrix(f),base);
        if(f.parent>=0){
            auto socket=Vector3Transform(f.socket,changes[f.parent]);
            m.m12=socket.x;m.m13=socket.y;m.m14=socket.z;
        }
        changes.push_back(m);
    }
    for(size_t i=0;i<pose.size();++i)pose[i]=MatrixMultiply(bindings_[i],changes[owner_[i]]);
}
}
