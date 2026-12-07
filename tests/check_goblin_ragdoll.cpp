#include "render/GoblinRagdoll.h"
#include "raymath.h"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace wilds {
namespace {
template<class T> T read(std::istream& in){
    T v{};
    if(!in.read(reinterpret_cast<char*>(&v),sizeof v))throw std::runtime_error("goblin rig fixture");
    return v;
}
Vector3 position(Matrix m){return {m.m12,m.m13,m.m14};}
}
void CheckGoblinRagdoll(const VoxelWorld& world){
    auto dragonDir=std::filesystem::path(__FILE__).parent_path().parent_path()/"assets/models/mobs/dragon";
    for(const auto& breed:DragonBreeds){
        std::ifstream rig(dragonDir/(std::string(breed.id)+".rig"),std::ios::binary);
        if(read<unsigned>(rig)!=0x31475244)throw std::runtime_error("dragon rig fixture");
        unsigned count=read<unsigned>(rig);read<unsigned>(rig);
        Vector3 origin{50.5f,202.5f,50.5f};
        GoblinPose bind;std::vector<GoblinRagdoll::RigJoint> joints;
        for(unsigned i=0;i<count;++i){
            auto nameSize=read<uint16_t>(rig);rig.seekg(nameSize,std::ios::cur);
            int parent=read<int>(rig);auto p=read<Vector3>(rig);auto q=read<Quaternion>(rig);auto s=read<Vector3>(rig);
            auto matrix=MatrixMultiply(MatrixScale(s.x,s.y,s.z),QuaternionToMatrix(q));
            matrix.m12=p.x;matrix.m13=p.y;matrix.m14=p.z;
            bind.push_back(MatrixMultiply(matrix,parent<0?MatrixTranslate(origin.x,origin.y,origin.z):bind[parent]));
            unsigned vertices=read<unsigned>(rig);
            std::vector<Vector3> points;Vector3 center{};
            for(unsigned v=0;v<vertices;++v){
                auto point=read<Vector3>(rig);points.push_back(point);center=Vector3Add(center,point);rig.seekg(24,std::ios::cur);
            }
            if(vertices)center=Vector3Scale(center,1.f/vertices);
            float radius=0;for(auto point:points)radius=std::max(radius,Vector3Distance(center,point));
            joints.push_back({parent,center,radius});
        }
        GoblinRagdoll sim;sim.BeginRig(origin,{.65f,-1,.5f},joints,bind,1);
        for(float age:{.12f,.45f,.95f,1.5f}){
            sim.Update(world,age,3.5f,5);
            for(unsigned i=0;i<count;++i){
                int parent=joints[i].parent;auto tip=position(sim.pose[i]);
                if(!std::isfinite(tip.x+tip.y+tip.z))throw std::runtime_error(std::string("nonfinite joints in ")+breed.id);
                if(parent<0)continue;
                auto socket=Vector3Transform(position(bind[i]),MatrixInvert(bind[parent]));
                if(Vector3Distance(tip,Vector3Transform(socket,sim.pose[parent]))>.003f)
                    throw std::runtime_error(std::string("detached dragon joint in ")+breed.id);
            }
        }
        if(sim.pose.front().m13>bind.front().m13-.15f)throw std::runtime_error(std::string("dragon did not fall: ")+breed.id);
    }
    auto asset=std::filesystem::path(__FILE__).parent_path().parent_path()/"assets/models/mobs/goblin/goblin.rig";
    std::ifstream in(asset,std::ios::binary);
    if(read<unsigned>(in)!=0x32475741)throw std::runtime_error("goblin rig signature");
    unsigned count=read<unsigned>(in),parts=read<unsigned>(in);read<unsigned>(in);
    std::vector<GoblinBone> bones;std::map<std::string,int> index;
    for(unsigned i=0;i<count;++i){
        std::string name(read<uint8_t>(in),' ');
        in.read(name.data(),name.size());index[name]=i;bones.push_back({name,read<float>(in)});
    }
    read<Vector3>(in);
    for(unsigned i=0;i<parts;++i){
        read<unsigned>(in);read<unsigned>(in);
        in.seekg(read<unsigned>(in)*8*sizeof(float),std::ios::cur);
    }
    read<unsigned>(in);read<float>(in);
    GoblinCorpse corpse{};corpse.pose.x=corpse.pose.z=50.5f;corpse.pose.y=200;corpse.kickZ=1;
    GoblinPose start;
    for(unsigned i=0;i<count;++i){
        auto p=read<Vector3>(in);auto m=QuaternionToMatrix(read<Quaternion>(in));
        m.m12=p.x+corpse.pose.x;m.m13=p.y+corpse.pose.y;m.m14=p.z+corpse.pose.z;start.push_back(m);
    }
    GoblinRagdoll sim;sim.Begin(corpse,bones,start);
    float widestGap=0;
    for(int tick=0;tick<=210;++tick){
        sim.Update(world,tick/60.f);
        for(std::string side:{".L",".R"}){
            for(auto [parent,child]:{std::pair{"upper_arm","forearm"},std::pair{"forearm","hand"},std::pair{"thigh","shin"},std::pair{"shin","foot"}}){
                int a=index.at(parent+side),b=index.at(child+side);
                Vector3 socket=Vector3Transform(position(start[b]),MatrixInvert(start[a]));
                widestGap=std::max(widestGap,Vector3Distance(Vector3Transform(socket,sim.pose[a]),position(sim.pose[b])));
            }
        }
        for(auto m:sim.pose)if(!std::isfinite(m.m13))throw std::runtime_error("non-finite ragdoll");
    }
    if(widestGap>.001f)throw std::runtime_error("ragdoll joint gap "+std::to_string(widestGap));
    GoblinRagdoll one,two;one.Begin(corpse,bones,start);two.Begin(corpse,bones,start);
    for(int frame=1;frame<=90;++frame){
        GoblinRagdoll::Contacts contacts;one.AddContacts(contacts);two.AddContacts(contacts);
        float age=frame/60.f;
        one.Update(world,age,GoblinCorpse::RestTime,1.8f,&contacts);
        two.Update(world,age,GoblinCorpse::RestTime,1.8f,&contacts);
    }
    if(Vector3Distance(position(one.pose[index.at("head")]),position(two.pose[index.at("head")]))<.13f)
        throw std::runtime_error("overlapping corpses did not separate");
    auto head=position(sim.pose[index.at("head")]);
    if(head.y<199.99f||head.y>200.60f)throw std::runtime_error("ragdoll head did not settle on ground "+std::to_string(head.y));
    sim.Update(world,GoblinCorpse::RestTime+GoblinCorpse::SinkTime*.5f);
    if(std::abs(sim.pose[index.at("head")].m13-(head.y-.9f))>.002f)throw std::runtime_error("ragdoll sink trajectory");
}
}
