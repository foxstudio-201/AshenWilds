#include "render/ItemContact.h"
#include "render/DragonRenderer.h"
#include "raymath.h"
#include "rlgl.h"
#include "render/GoblinRenderer.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <unordered_set>

namespace wilds {
namespace {
const std::filesystem::path directory="assets/models/mobs/dragon";
template<class T> T get(std::istream& in){
    T v{};
    if(!in.read(reinterpret_cast<char*>(&v),sizeof(v)))throw std::runtime_error("Incomplete dragon model");
    return v;
}
std::string text(std::istream& in){
    std::string s(get<uint16_t>(in),'\0');
    if(!in.read(s.data(),s.size()))throw std::runtime_error("Incomplete dragon name");
    return s;
}
void flag(Shader s,const char* name,int v){SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_INT);}
Vector3 transformDirection(Vector3 v,const Matrix& m){
    return {m.m0*v.x+m.m4*v.y+m.m8*v.z,m.m1*v.x+m.m5*v.y+m.m9*v.z,m.m2*v.x+m.m6*v.y+m.m10*v.z};
}
float wingTuck(const Dragon& d){
    const auto& w=d.weights;
    return std::clamp(w[int(DragonMotion::Idle)]+w[int(DragonMotion::Walk)]+w[int(DragonMotion::Run)]
                     +w[int(DragonMotion::Sit)]+w[int(DragonMotion::Sleep)]+d.diveTuck.angle,0.f,1.f);
}
}
void DragonRenderer::Rig::Load(int breed){
    auto name=std::string(DragonBreeds[breed].id);
    std::ifstream in(directory/(name+".rig"),std::ios::binary);
    if(get<uint32_t>(in)!=0x31475244)throw std::runtime_error("Invalid dragon rig "+name);
    unsigned jointCount=get<unsigned>(in),animations=get<unsigned>(in);
    if(jointCount>256||!jointCount||!animations||animations>128)throw std::runtime_error("Invalid dragon skeleton "+name);
    static_assert(sizeof(Pose)==40&&sizeof(Vertex)==36);
    for(unsigned i=0;i<jointCount;++i){
        Bone b;b.name=text(in);
        std::transform(b.name.begin(),b.name.end(),b.name.begin(),[](unsigned char c){return char(std::tolower(c));});
        b.parent=get<int>(in);b.rest=get<Pose>(in);
        unsigned count=get<unsigned>(in);
        if(b.parent>=int(i)||b.parent< -1||count%3||vertices+count>500000)throw std::runtime_error("Invalid dragon geometry "+name);
        b.vertices.resize(count);
        if(!in.read(reinterpret_cast<char*>(b.vertices.data()),count*sizeof(Vertex)))throw std::runtime_error("Missing dragon geometry");

        vertices+=int(b.vertices.size());bones.push_back(std::move(b));
    }
    for(int i=0;i<int(bones.size());++i){
        auto& b=bones[i];const auto& n=b.name;
        b.tailBranch=n.find("tail")!=std::string::npos||(b.parent>=0&&bones[b.parent].tailBranch);
        if(n=="head")head=i;
        if(n=="righthead"&&name=="zippleback")otherHead=i;
        if(n=="saddle"&&b.vertices.size()>=36){
            saddle=i;
            auto low=b.vertices.front().p,high=low;
            for(int v=1;v<36;++v){low=Vector3Min(low,b.vertices[v].p);high=Vector3Max(high,b.vertices[v].p);}
            saddleTop={(low.x+high.x)*.5f,high.y,(low.z+high.z)*.5f};
        }
        if(n=="headmuzzle")muzzle=i;
        if(n=="head"||(name=="zippleback"&&n=="righthead")){
            b.drive=JointDrive::Head;b.rightHead=n=="righthead";
        }else if(n.find("tailwing")!=std::string::npos||n.find("tailfin")!=std::string::npos||n.find("hipwing")!=std::string::npos){
            b.drive=JointDrive::Fin;
            b.weight=n.starts_with("left")?1.f:-1.f;
        }else if(b.tailBranch&&!b.vertices.empty()&&
                 (n.ends_with("tip")||n=="tailb"||n=="tail1b"||n.ends_with("tail")||n.starts_with("tailbase")||n.starts_with("tailbse")||
                  (n.find("tail")!=std::string::npos&&std::isdigit(static_cast<unsigned char>(n.back()))))&&
                 n.find("spike")==std::string::npos&&n.find("det")==std::string::npos){
            b.drive=JointDrive::Tail;
        }else if(n.find("thigh")!=std::string::npos||n=="leftarm"||n=="rightarm"||n.find("shin")!=std::string::npos){
            b.drive=JointDrive::Leg;b.weight=n.find("shin")!=std::string::npos?.40f:.60f;
        }else if(n.find("wingarm")!=std::string::npos||n.find("wingfarm")!=std::string::npos||
                 n=="leftwarm"||n=="rightwarm"||n=="wingal"||n=="wingar"||n=="wingfal"||n=="wingfar"){
            b.drive=JointDrive::Wing;
            b.weight=(n.starts_with("left")||n.ends_with('l')?1.f:-1.f)*(n.ends_with('m')&&n.find("armm")!=std::string::npos?.22f:.48f);
        }
    }
    for(unsigned i=0;i<animations;++i){
        Clip clip;clip.name=text(in);
        std::transform(clip.name.begin(),clip.name.end(),clip.name.begin(),[](unsigned char c){return char(std::tolower(c));});
        clip.duration=get<float>(in);unsigned tracks=get<uint16_t>(in);
        if(!(clip.duration>0)||tracks>jointCount)throw std::runtime_error("Invalid dragon animation");
        for(unsigned j=0;j<tracks;++j){
            Track tr;tr.bone=get<uint16_t>(in);unsigned count=get<uint16_t>(in);
            if(tr.bone>=jointCount||count==0||count>8000)throw std::runtime_error("Invalid dragon track");
            if(bones[tr.bone].tailBranch){
                in.ignore(count*sizeof(Pose));
                if(!in)throw std::runtime_error("Missing dragon keyframes");
                continue;
            }
            tr.frames.resize(count);
            if(!in.read(reinterpret_cast<char*>(tr.frames.data()),count*sizeof(Pose)))throw std::runtime_error("Missing dragon keyframes");
            clip.tracks.push_back(std::move(tr));
        }
        clips.push_back(std::move(clip));
    }
    if(in.peek()!=std::char_traits<char>::eof()){
        auto format=get<uint32_t>(in);
        if(format!=0x31474e57&&format!=0x32474e57&&format!=0x33474e57)throw std::runtime_error("Invalid dragon skin extension");
        unsigned panels=get<unsigned>(in);
        if(panels>vertices/3u)throw std::runtime_error("Invalid dragon membrane count");
        for(unsigned i=0;i<panels;++i){
            unsigned owner=get<uint16_t>(in),start=get<unsigned>(in),count=get<unsigned>(in);
            if(owner>=bones.size()||count==0||count%3||start>bones[owner].vertices.size()||count>bones[owner].vertices.size()-start)
                throw std::runtime_error("Invalid dragon membrane range");
            auto& b=bones[owner];
            b.railAnchors=format==0x33474e57;
            b.ties.resize(b.vertices.size());
            for(unsigned j=start;j<start+count;++j){
                auto& tie=b.ties[j];
                tie.first=get<uint16_t>(in);tie.second=get<uint16_t>(in);tie.weight=get<float>(in);
                if(unsigned(tie.first)>=bones.size()||unsigned(tie.second)>=bones.size()||!(tie.weight>=0&&tie.weight<=1))
                    throw std::runtime_error("Invalid dragon wing joint");
                if(format!=0x31474e57){
                    tie.rim=get<uint16_t>(in);tie.rimWeight=get<float>(in);
                    if(unsigned(tie.rim)>=bones.size()||!(tie.rimWeight>=0&&tie.rimWeight<=1))throw std::runtime_error("Invalid wing rim binding");
                    if(b.railAnchors){tie.a=get<Vector3>(in);tie.b=get<Vector3>(in);tie.edge=get<Vector3>(in);}
                }
            }
        }
    }
    BindSkeleton();
    if(vertices>500000)throw std::runtime_error("Invalid dragon geometry "+name);
    if(breed==NightFury){
        int offset=0;
        for(int i=0;i<int(bones.size());++i){
            const auto& b=bones[i];
            if(b.name=="chest"||b.name=="spikesback"||b.name=="tail1"){
                for(int j=0;j+36<=int(b.vertices.size());j+=36){
                    auto lo=b.vertices[j].p,hi=lo;
                    for(int k=j+1;k<j+36;++k){lo=Vector3Min(lo,b.vertices[k].p);hi=Vector3Max(hi,b.vertices[k].p);}
                    if(hi.x-lo.x>.09f)continue;
                    Vector3 tip{};int count=0;
                    for(int k=j;k<j+36;++k)if(b.vertices[k].p.y>=hi.y-.012f){tip=Vector3Add(tip,b.vertices[k].p);++count;}
                    tip=Vector3Scale(tip,1.f/count);
                    float along=(b.name=="tail1"?2.f:b.name=="spikesback"?1.f:0.f)+tip.z;
                    crest.push_back({i,offset+j,tip,along});
                }
            }
            offset+=int(b.vertices.size());
        }
        std::sort(crest.begin(),crest.end(),[](const auto& a,const auto& b){return a.along>b.along;});
    }
    for(auto& bone:bones){
        Vector3 center{};float radius=0;
        for(auto& v:bone.vertices)center=Vector3Add(center,v.p);
        if(!bone.vertices.empty())center=Vector3Scale(center,1.f/float(bone.vertices.size()));
        for(auto& v:bone.vertices)radius=std::max(radius,Vector3Distance(center,v.p));
        joints.push_back({bone.parent,center,radius});
    }
    auto find=[&](const char* suffix,int fallback){
        int best=fallback;
        size_t match=std::string::npos;
        for(int i=0;i<int(clips.size());++i)if(clips[i].name.ends_with(suffix)&&clips[i].name.size()<match){best=i;match=clips[i].name.size();}
        return best;
    };
    motions[0]=find("idle",0);motions[1]=find("walk",motions[0]);
    motions[2]=find("flap",find("fly",motions[0]));motions[3]=find("glide",motions[2]);motions[4]=find("dive",motions[3]);
    motions[5]=find("takeoff",find("flyup",motions[2]));
    motions[6]=find("land",find("hover",motions[3]));
    motions[int(DragonMotion::Climb)]=find("flyup",motions[2]);
    motions[int(DragonMotion::Hover)]=find("hover",motions[2]);
    motions[int(DragonMotion::Run)]=find("run",motions[1]);
    motions[int(DragonMotion::Sit)]=find("sit",motions[0]);
    motions[int(DragonMotion::Sleep)]=find("sleep",motions[int(DragonMotion::Sit)]);
    gestures={-1,find("bite",find("bite_right",find("bite_left",-1))),
              find("roar",find("headgrowl",-1)),find("headcurious",find("alert",-1)),find("breath",-1)};
    if(breed==NightFury&&gestures[int(DragonGesture::Breath)]>=0){
        // Use the authored lower-jaw hinge and its widest breath pose.
        for(const auto& track:clips[gestures[int(DragonGesture::Breath)]].tracks){
            if(bones[track.bone].name!="jaw")continue;
            plasmaJaw=track.bone;
            const auto rest=bones[plasmaJaw].rest.q;
            float smallestDot=1;
            for(const auto& frame:track.frames){
                float dot=std::abs((rest.x*frame.q.x+rest.y*frame.q.y+rest.z*frame.q.z+rest.w*frame.q.w));
                if(dot<smallestDot){smallestDot=dot;openJaw=frame.q;}
            }
        }
    }
    if(DragonBreeds[breed].flies){
        MeasureWingbeat();
        LoadWingPose(directory/(name+".roll"),true);
    }
    const auto foldPath=directory/(name+".fold");
    if(std::filesystem::exists(foldPath)){
        LoadWingPose(foldPath,false);
        for(size_t state=0;state<motions.size();++state){
            auto first=Sample(motions[state],0);
            for(const auto& key:foldPose)foldStart[state].push_back(first[key.first].q);
        }
    }
    // Older rigs have no individually animated rib pivots.
    bool bakedRibs=std::any_of(bones.begin(),bones.end(),[](const Bone& b){return b.name.starts_with("rib.");});
    if(DragonBreeds[breed].flies&&!bakedRibs){
        auto folded=Sample(motions[int(DragonMotion::Idle)],0);
        for(int i=0;i<int(bones.size());++i){
            const auto& b=bones[i];
            const auto& n=b.name;
            if(!b.flightWing||n.find("claw")!=std::string::npos||n.find("arm")!=std::string::npos)continue;
            if(n.find("finger")!=std::string::npos||n.find("wf")!=std::string::npos||
               n.find("wingf")!=std::string::npos||n.find("half")!=std::string::npos||
               ((n.starts_with("leftwing")||n.starts_with("rightwing"))&&std::isdigit(static_cast<unsigned char>(n.back()))))
                foldedFingers.emplace_back(i,folded[i].q);
        }
    }
    std::ifstream options(directory/(name+".skins"));
    for(std::string path;std::getline(options,path);)if(!path.empty())coats.push_back(path);
    skins[0]=LoadTexture((directory/(name+".png")).string().c_str());
    if(!skins[0].id)throw std::runtime_error("Missing dragon skin "+name);
    TraceLog(LOG_INFO,"DRAGON: %s, %d joints, %d animations",name.c_str(),int(jointCount),int(animations));
}
void DragonRenderer::Rig::PrepareMembrane(Bone& b){
    if(!b.ties.empty()){
        b.membrane=true;
        int count=0;
        for(size_t j=0;j<b.vertices.size();++j)if(b.ties[j].first>=0){
            b.panelTip=Vector3Add(b.panelTip,b.vertices[j].p);++count;
        }
        b.panelTip=Vector3Scale(b.panelTip,1.f/count);
        float closest=1e20f;
        for(int j=0;j<int(b.vertices.size());++j)if(b.ties[j].first>=0&&b.vertices[j].flex>0){
            float dist=Vector3DistanceSqr(b.vertices[j].p,b.panelTip);
            if(dist<closest){closest=dist;b.panelProbe=j;}
        }
        return;
    }
    if(b.name.find("claw")!=std::string::npos||std::none_of(b.vertices.begin(),b.vertices.end(),[](const Vertex& v){return v.flex>0;}))return;
    std::vector<Vertex> mesh;
    int panels=0;
    for(size_t i=0;i<b.vertices.size();){
        const auto* face=b.vertices.data()+i;
        if(i+12>b.vertices.size()||face[2].flex<=0||face[5].flex<=0||face[8].flex<=0||face[11].flex<=0){
            mesh.push_back(b.vertices[i++]);continue;
        }
        const auto& a=face[0];const auto& c=face[1];const auto& e=face[4];const auto& f=face[7];
        float width=Vector3Distance(a.p,c.p),height=Vector3Distance(a.p,f.p);
        if(std::min(width,height)<.10f){
            for(int j=0;j<12;++j){auto v=face[j];v.flex=0;mesh.push_back(v);}
            i+=12;continue;
        }
        b.membrane=true;++panels;b.panelTip=Vector3Add(b.panelTip,face[2].p);
        int cols=std::clamp(int(std::ceil(width*2)),3,6),rows=std::clamp(int(std::ceil(height*2)),3,6);
        auto sample=[&](int ix,int iy){
            float u=float(ix)/cols,v=float(iy)/rows;
            float weight=ix==0||iy==0||ix==cols||iy==rows?0.f:std::sin(PI*u)*std::sin(PI*v);
            return Vertex{Vector3Lerp(Vector3Lerp(a.p,c.p,u),Vector3Lerp(f.p,e.p,u),v),a.n,
                Vector2Lerp(Vector2Lerp(a.uv,c.uv,u),Vector2Lerp(f.uv,e.uv,u),v),
                std::min(.38f,.16f*std::min(width,height))*weight};
        };
        for(int y=0;y<rows;++y)for(int x=0;x<cols;++x){
            auto v0=sample(x,y),v1=sample(x+1,y),v2=sample(x+1,y+1),v3=sample(x,y+1);
            mesh.insert(mesh.end(),{v0,v1,v2,v0,v2,v3});
        }
        i+=12;
    }
    if(panels)b.panelTip=Vector3Scale(b.panelTip,1.f/panels);
    b.vertices=std::move(mesh);
}
void DragonRenderer::Rig::BindSkeleton(){
    std::vector<Matrix> bind(bones.size());
    std::vector<int> links(bones.size());
    tailSockets.resize(bones.size());
    for(size_t i=0;i<bones.size();++i){
        const auto& b=bones[i];
        auto m=MatrixMultiply(MatrixScale(b.rest.s.x,b.rest.s.y,b.rest.s.z),QuaternionToMatrix(b.rest.q));
        m.m12=b.rest.p.x;m.m13=b.rest.p.y;m.m14=b.rest.p.z;
        bind[i]=b.parent<0?m:MatrixMultiply(m,bind[b.parent]);
        bones[i].inverseBind=MatrixInvert(bind[i]);
        tailSockets[i].parent=b.parent;
        if(b.drive!=JointDrive::Tail)continue;
        for(int parent=b.parent;parent>=0;parent=bones[parent].parent){
            if(bones[parent].drive!=JointDrive::Tail)continue;
            auto tip=Vector3Transform({bind[i].m12,bind[i].m13,bind[i].m14},MatrixInvert(bind[parent]));
            if(Vector3LengthSqr(tip)>.0001f){
                tailSockets[parent].tip=Vector3Add(tailSockets[parent].tip,tip);
                ++links[parent];
            }
            break;
        }
    }
    int meshOffset=0;
    for(size_t i=0;i<bones.size();++i){
        auto& b=bones[i];
        const auto& n=b.name;
        b.flightWing=(b.parent>=0&&bones[b.parent].flightWing)||(!b.tailBranch&&
            (n.starts_with("leftwing")||n.starts_with("rightwing")||n.starts_with("lefthindwing")||n.starts_with("righthindwing")||n=="leftarmbase"||n=="rightarmbase"||
             n=="wingal"||n=="wingar"));
        b.sole=(b.parent>=0&&bones[b.parent].sole)||n.find("feet")!=std::string::npos||n.find("paw")!=std::string::npos||n.find("foot")!=std::string::npos;
        b.hindLeg=(b.parent>=0&&bones[b.parent].hindLeg)||n.find("thigh")!=n.npos||n.find("backpaw")!=n.npos;
        b.wingRoot=b.flightWing?(b.parent>=0&&bones[b.parent].flightWing?bones[b.parent].wingRoot:int(i)):-1;
        int original=int(b.vertices.size());
        // Capture rigid cubes before the membrane is retessellated. The skin ties
        // identify fabric vertices, which must remain attached to the corrected rails.
        bool torso=n=="chest"||n=="body"||n=="belly"||n=="main"||n=="torso"||n=="chest1";
        if(torso||b.flightWing)for(int k=0;k+36<=original;k+=36){
            if(!b.ties.empty()&&b.ties[k].first>=0)continue;
            BoundingBox box{b.vertices[k].p,b.vertices[k].p};
            std::array<Vector3,6> faces{};
            for(int v=0;v<36;++v){
                auto point=b.vertices[k+v].p;
                box.min=Vector3Min(box.min,point);box.max=Vector3Max(box.max,point);
                faces[v/6]=Vector3Add(faces[v/6],Vector3Scale(point,1.f/6));
            }
            if(torso){
                auto span=Vector3Subtract(box.max,box.min);
                if(std::min({span.x,span.y,span.z})>.10f)torsoBoxes.push_back({int(i),box});
                continue;
            }
            float longest=0;Vector3 a{},end{};
            for(int u=0;u<6;++u)for(int v=u+1;v<6;++v){
                float length=Vector3Distance(faces[u],faces[v]);
                if(length>longest){longest=length;a=faces[u];end=faces[v];}
            }
            if(longest<.12f)continue;
            auto axis=Vector3Normalize(Vector3Subtract(end,a));
            float radius=0;
            for(int v=0;v<36;++v){
                auto delta=Vector3Subtract(b.vertices[k+v].p,a);
                radius=std::max(radius,Vector3Length(Vector3CrossProduct(delta,axis)));
            }
            int samples=std::clamp(int(std::ceil(longest/.23f)),2,24);
            auto& points=wingRails[b.wingRoot];
            for(int s=0;s<=samples;++s)points.push_back({int(i),Vector3Lerp(a,end,float(s)/samples),radius});
        }
        PrepareMembrane(b);
        if(b.flightWing&&n.starts_with("rib.")&&!n.ends_with(".tip")){
            for(const auto& v:b.vertices)if(Vector3LengthSqr(v.p)>Vector3LengthSqr(b.foldTip))b.foldTip=v.p;
            b.tuckJoint=Vector3LengthSqr(b.foldTip)>.04f;
        }
        const int count=int(b.vertices.size());
        vertices+=count-original;
        if(count&&!b.flightWing&&!b.tailBranch&&b.drive!=JointDrive::Fin){
            if(!bodySurfaces.empty()&&bodySurfaces.back().first+bodySurfaces.back().count==meshOffset)bodySurfaces.back().count+=count;
            else bodySurfaces.push_back({meshOffset,count});
        }
        meshOffset+=count;
        if(b.flightWing||b.sole){
            for(int j=0;j<int(b.vertices.size());++j){
                const auto p=b.vertices[j].p;
                if(!b.ties.empty()&&b.ties[j].first>=0){
                    if(!b.railAnchors)b.ties[j].a=b.ties[j].b=b.ties[j].edge=Vector3Transform(p,bind[i]);
                    b.ties[j].normal=Vector3Normalize(transformDirection(b.vertices[j].n,bind[i]));
                }
                if(std::none_of(b.contacts.begin(),b.contacts.end(),[&](int k){return Vector3DistanceSqr(b.vertices[k].p,p)<1.e-10f;}))
                    b.contacts.push_back(j);
            }
        }
        if(b.flightWing)for(size_t j=0;j<b.vertices.size();++j){
            if(!b.ties.empty()&&b.ties[j].first>=0)continue;
            const auto& v=b.vertices[j];
            auto bound=Vector3Transform(v.p,bind[i]);
            auto& root=bones[b.wingRoot];
            auto p=Vector3Transform(bound,root.inverseBind);
            if(Vector3LengthSqr(p)>Vector3LengthSqr(root.foldTip)){
                root.foldTip=p;root.tuckJoint=true;root.wingSide=bound.x<0?-1:1;
            }
            auto& tip=wingTips[bound.x<0?0:1];
            if(std::abs(bound.x)>tip.span)tip={int(i),meshOffset-count+int(j),v.p,std::abs(bound.x)};
        }
        if(n.find("eye")!=n.npos&&n.find("lid")==n.npos&&!b.vertices.empty()){
            int j=int(i);
            while(j>=0&&j!=head&&j!=otherHead)j=bones[j].parent;
            if(j>=0)eyes[j==otherHead?1:0].push_back(int(i));
        }
        if(b.drive!=JointDrive::Head)continue;
        int next=int(i);
        float length=0;
        for(int j=b.parent;j>=0;j=bones[j].parent){
            auto& neck=bones[j];
            if(neck.name.find("neck")==std::string::npos||neck.name.ends_with("rot"))continue;
            float span=Vector3Distance(Vector3Transform({},bind[next]),Vector3Transform({},bind[j]));
            if(span<.001f)continue;
            neck.drive=JointDrive::Neck;neck.rightHead=b.rightHead;neck.weight=span;
            next=j;length+=span;
        }
        b.weight=.84f*length/(.55f+length);
        for(int j=b.parent;j>=0;j=bones[j].parent){
            if(bones[j].drive==JointDrive::Neck)bones[j].weight*=b.weight/length;
        }
    }
    // Retain the order of the rigid ribs in each open fan. A shared target
    // bearing collapses adjacent ribs onto one another when the wrist folds.
    for(const auto& [root,rails]:wingRails){
        std::vector<std::pair<float,int>> fan;
        const float side=bind[root].m12<0?-1.f:1.f;
        for(size_t first=0;first<rails.size();){
            size_t end=first+1;
            int joint=rails[first].joint;
            while(end<rails.size()&&rails[end].joint==joint)++end;
            auto& bone=bones[joint];
            if(joint!=root&&bone.tuckJoint){
                Vector3 a=rails[first].p,b=rails[end-1].p;
                if(Vector3LengthSqr(a)>Vector3LengthSqr(b))std::swap(a,b);
                bone.foldTip=Vector3Subtract(b,a);
                auto axis=transformDirection(bone.foldTip,bind[joint]);
                fan.emplace_back(std::atan2(side*axis.x,axis.z),joint);
            }
            first=end;
        }
        std::sort(fan.begin(),fan.end());
        const float spacing=std::clamp(25.f/std::max(1,int(fan.size())-1),2.75f,5.f);
        for(size_t i=0;i<fan.size();++i)
            bones[fan[i].second].foldBearing=side*(4.f+spacing*float(i))*DEG2RAD;
    }
    for(size_t i=0;i<bones.size();++i){
        auto& bone=bones[i];
        if(bone.flightWing&&bone.wingRoot!=int(i)){
            const auto& root=bones[bone.wingRoot];
            const auto shoulder=Vector3Transform({},bind[bone.wingRoot]);
            const auto pivot=Vector3Transform({},bind[i]);
            const float reach=Vector3Length(transformDirection(root.foldTip,bind[bone.wingRoot]));
            const float span=std::clamp(Vector3Distance(shoulder,pivot)/std::max(.01f,reach),0.f,1.f);
            // Several species attach all the fan ribs directly at the wrist pivot.
            const bool finger=bone.name.starts_with("rib.")||bone.name.find("claw")!=std::string::npos;
            bone.rollSpan=std::max({bones[bone.parent].rollSpan,span,finger?.85f:0.f});
            if(bone.name.ends_with(".tip"))bone.rollSpan=1.f;
        }
        if(links[i])tailSockets[i].tip=Vector3Scale(tailSockets[i].tip,1.f/links[i]);
        else if(bones[i].drive==JointDrive::Tail){
            auto inv=MatrixInvert(bind[i]);
            Vector3 axis{0,0,1};
            for(int p=bones[i].parent;p>=0;p=bones[p].parent){
                if(bones[p].drive!=JointDrive::Tail)continue;
                auto behind=Vector3Transform({bind[p].m12,bind[p].m13,bind[p].m14},inv);
                if(Vector3LengthSqr(behind)>.0001f){axis=Vector3Negate(Vector3Normalize(behind));break;}
            }
            float extent=0;
            Vector3 farthest{};
            for(const auto& v:bones[i].vertices){
                extent=std::max(extent,Vector3DotProduct(v.p,axis));
                if(Vector3LengthSqr(v.p)>Vector3LengthSqr(farthest))farthest=v.p;
            }
            tailSockets[i].tip=extent>.01f?Vector3Scale(axis,extent):farthest;
        }
        auto& socket=tailSockets[i];
        float length=Vector3Length(socket.tip);
        if(length>.001f){
            Vector3 axis=Vector3Scale(socket.tip,1.f/length);
            float radius=0,baseRadius=0;
            for(const auto& v:bones[i].vertices){
                float along=Vector3DotProduct(v.p,axis);
                auto nearest=Vector3Scale(axis,std::clamp(along,0.f,length));
                float thickness=Vector3Distance(v.p,nearest);
                if(along>=length*.30f)radius=std::max(radius,thickness);
                if(along<=length*.70f)baseRadius=std::max(baseRadius,thickness);
            }
            socket.clearance=std::max(.035f,.018f+radius);
            for(int p=bones[i].parent;p>=0;p=bones[p].parent){
                if(bones[p].drive!=JointDrive::Tail)continue;
                tailSockets[p].clearance=std::max(tailSockets[p].clearance,.018f+baseRadius);
                break;
            }
        }
    }
    for(size_t i=0;i<bones.size();++i){
        auto& b=bones[i];
        if(b.drive!=JointDrive::Fin||b.parent<0)continue;
        if(bones[b.parent].drive!=JointDrive::Fin){
            // One hinge for a whole fan. Its spars and the fabric between them
            // inherit the same fan angle, including rigs with a single tail sheet.
            b.fin.hinge=true;
            b.fin.bindAxes=bind[i];
            b.fin.bindAxes.m12=b.fin.bindAxes.m13=b.fin.bindAxes.m14=0;
            Vector3 pivot=Vector3Transform({},bind[i]),rim{};
            for(size_t j=i;j<bones.size();++j){
                int root=int(j);
                while(root!=int(i)&&root>=0&&bones[root].drive==JointDrive::Fin)root=bones[root].parent;
                if(root!=int(i))continue;
                for(const auto& v:bones[j].vertices){
                    auto delta=Vector3Subtract(Vector3Transform(v.p,bind[j]),pivot);
                    if(std::abs(delta.x)>std::abs(rim.x))rim=delta;
                }
            }
            // Sweep the outside spar aft by the length lost as its span closes.
            const float length=std::hypot(rim.x,rim.z);
            b.fin.rearSweep=length>.001f?rim.x/(length+std::abs(rim.z)):0.f;
        }
        if(b.name.find("tailwing")==std::string::npos)continue;
        auto invParent=MatrixInvert(bind[b.parent]);
        auto finFromParent=MatrixMultiply(bind[i],invParent);
        for(size_t j=0;j<bones.size();++j){
            if(bones[j].drive!=JointDrive::Tail)continue;
            int parent=bones[j].parent;
            while(parent>=0&&parent!=b.parent&&bones[parent].drive!=JointDrive::Tail)parent=bones[parent].parent;
            if(parent!=b.parent)continue;
            auto tipFromParent=MatrixMultiply(bind[j],invParent);
            auto pivot=Vector3Transform({},tipFromParent);
            float span=Vector3Length(pivot);
            if(span<.001f)continue;
            auto along=Vector3Scale(pivot,1/span);
            b.fin.tip=int(j);b.fin.tipFromParent=tipFromParent;
            for(const auto& v:b.vertices){
                float distance=Vector3DotProduct(Vector3Transform(v.p,finFromParent),along);
                float t=std::clamp((distance/span-.55f)/.9f,0.f,1.f);
                b.fin.weights.push_back(t*t*(3-2*t));
            }
            break;
        }
    }
}
void DragonRenderer::Rig::LoadWingPose(const std::filesystem::path& path,bool rolling){
    std::ifstream file(path,std::ios::binary);
    const uint32_t magic=rolling?0x314c4f52:0x31444c46;
    if(!file||get<uint32_t>(file)!=magic)throw std::runtime_error("Invalid wing pose: "+path.string());
    for(unsigned i=0;i<bones.size();++i){
        if(!bones[i].flightWing)continue;
        const auto joint=text(file);
        if(joint!=bones[i].name)throw std::runtime_error(path.string()+": expected wing joint "+bones[i].name+", found "+joint);
        const auto pose=get<Pose>(file);
        if(rolling)rollPose.push_back({i,{pose,get<Pose>(file)}});
        else foldPose.emplace_back(i,pose);
    }
    if(file.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Unexpected joints in "+path.string());
}
void DragonRenderer::Rig::MeasureWingbeat(){
    const auto& tip=wingTips[wingTips[0].span>wingTips[1].span?0:1];
    if(tip.joint<0)return;
    constexpr int samples=96;
    float widest=-1;
    for(auto state:{DragonMotion::Flap,DragonMotion::Climb,DragonMotion::Hover}){
        int clip=motions[int(state)];
        if(wingCycles.contains(clip))continue;
        std::array<float,samples> heights;
        for(int i=0;i<samples;++i){
            auto pose=Sample(clip,clips[clip].duration*i/samples);
            Vector3 point=tip.local;
            for(int j=tip.joint;j>=0&&bones[j].flightWing;j=bones[j].parent){
                const auto& joint=pose[j];
                point=Vector3Add(Vector3RotateByQuaternion(Vector3Multiply(point,joint.s),joint.q),joint.p);
            }
            heights[i]=point.y;
            if((state==DragonMotion::Hover||state==DragonMotion::Flap)&&std::abs(point.x)>widest){
                widest=std::abs(point.x);
                spreadPose=pose;
            }
        }
        auto [low,high]=std::minmax_element(heights.begin(),heights.end());
        int top=int(high-heights.begin()),bottom=top,end=top+samples;
        for(int i=top+1;i<top+samples;++i){
            float h=heights[i%samples];
            if(h<heights[bottom%samples])bottom=i;
            if(heights[bottom%samples]<std::lerp(*low,*high,.35f)&&h>std::lerp(*low,*high,.85f)&&
               h>=heights[(i-1)%samples]&&h>=heights[(i+1)%samples]){
                end=i;break;
            }
        }
        if(bottom==top)bottom=top+samples/2;
        wingCycles[clip]={float(top)/samples,float(bottom)/samples,float(end)/samples};
    }
}
std::vector<DragonRenderer::Pose> DragonRenderer::Rig::Wingbeat(int clip,float phase) const{
    auto cycle=wingCycles.at(clip);
    float u=phase<.5f?std::lerp(cycle.top,cycle.bottom,phase*2):
                       std::lerp(cycle.bottom,cycle.end,phase*2-1);
    auto pose=Sample(clip,u*clips[clip].duration);
    if(phase>.92f){
        auto start=Sample(clip,cycle.top*clips[clip].duration);
        float t=(phase-.92f)/.08f;
        for(size_t i=0;i<pose.size();++i)pose[i]=Mix(pose[i],start[i],t*t*(3-2*t));
    }
    return pose;
}
std::vector<Matrix> DragonRenderer::Rig::SkinTransforms(const std::vector<Matrix>& pose) const{
    std::vector<Matrix> transforms(pose.size());
    for(size_t i=0;i<pose.size();++i)transforms[i]=MatrixMultiply(bones[i].inverseBind,pose[i]);
    return transforms;
}
Vector3 DragonRenderer::Rig::SkinPanel(const PanelTie& tie,const std::vector<Matrix>& skin){
    auto p=Vector3Lerp(Vector3Transform(tie.a,skin[tie.first]),Vector3Transform(tie.b,skin[tie.second]),tie.weight);
    return tie.rimWeight>0?Vector3Lerp(p,Vector3Transform(tie.edge,skin[tie.rim]),tie.rimWeight):p;
}
float DragonRenderer::Rig::GroundContact(const Dragon& d,const VoxelWorld& world,Matrix body,std::vector<Matrix>& pose) const{
    float plane=d.travel==DragonTravel::Ground?d.y:d.travel==DragonTravel::Cruising?d.groundY:d.landingY;
    float gap=std::max(0.f,d.y-plane);
    float blend=d.travel==DragonTravel::Cruising?0.f:std::clamp(1.f-gap/(1.6f*d.Size()),0.f,1.f);
    blend*=blend*(3-2*blend);
    if(d.travel==DragonTravel::Ground||d.PreparingLaunch()){
        float standing=d.weights[int(DragonMotion::Idle)]+d.weights[int(DragonMotion::Land)]+d.weights[int(DragonMotion::Takeoff)];
        blend*=std::clamp(standing,0.f,1.f);
    }
    auto surface=[&](Vector3 point){
        int x=int(std::floor(point.x)),z=int(std::floor(point.z)),top=int(std::floor(plane+.55f));
        for(int y=top;y>=top-2;--y){
            auto block=world.BodyMaterial(x,y,z);
            if(IsSolid(block)){
                float topY=y+BlockSurface(block,point.x-x,point.z-z);
                if(topY<=plane+.60f)return topY;
            }
        }
        return -1.e10f;
    };
    auto inverse=MatrixInvert(body);
    const float rearContact=d.travel==DragonTravel::Approaching?blend:std::clamp((d.contactTime-.48f)/.27f,0.f,1.f);
    if(blend>.0001f){
        float support=-1.e10f;
        for(size_t i=0;i<bones.size();++i){
            if(!bones[i].sole||bones[i].contacts.empty()||(rearContact>.01f&&!bones[i].hindLeg))continue;
            auto m=MatrixMultiply(pose[i],body);
            Vector3 lowest{0,1.e10f,0};
            for(int j:bones[i].contacts){
                auto p=Vector3Transform(bones[i].vertices[j].p,m);if(p.y<lowest.y)lowest=p;
            }
            support=std::max(support,surface(lowest)+gap-lowest.y);
        }
        if(support < -1.e8f){support=0;blend=0;}
        auto offset=transformDirection({0,support*blend,0},inverse);
        for(auto& m:pose){m.m12+=offset.x;m.m13+=offset.y;m.m14+=offset.z;}
    }
    if(d.travel==DragonTravel::Ground||rearContact>.001f){
        for(int foot=0;foot<int(bones.size());++foot){
            const auto& b=bones[foot];
            if(!b.sole||b.contacts.empty()||(b.parent>=0&&bones[b.parent].sole))continue;
            auto m=MatrixMultiply(pose[foot],body);Vector3 tip{0,1e9f,0};
            for(int j:b.contacts){auto p=Vector3Transform(b.vertices[j].p,m);if(p.y<tip.y)tip=p;}
            float ground=surface(tip);if(ground < -1e8f)continue;
            float contactHeight=ground+rearContact*(gap+(b.hindLeg?0.f:.22f*d.Size()));
            float correction=std::clamp(contactHeight-tip.y,-.75f*d.Size(),.68f*d.Size());
            // Keep the authored foot lift over level ground during a stride.
            if(correction<0)correction=std::lerp(std::max(correction,std::min(0.f,ground-d.y)),correction,rearContact);
            if(std::abs(correction)<.008f)continue;
            auto goal=Vector3Transform(Vector3Add(tip,{0,correction,0}),inverse);
            auto end=Vector3Transform(tip,inverse);
            for(int j=b.parent,depth=0;j>=0&&depth<3;j=bones[j].parent,++depth){
                const auto& n=bones[j].name;
                if(n.find("leg")==n.npos&&n.find("arm")==n.npos&&n.find("thigh")==n.npos&&n.find("shin")==n.npos&&n.find("tibia")==n.npos)break;
                Vector3 pivot=Vector3Transform({},pose[j]),a=Vector3Subtract(end,pivot),v=Vector3Subtract(goal,pivot);
                Vector3 axis=Vector3CrossProduct(a,v);
                if(Vector3LengthSqr(axis)<1.e-8f)continue;
                auto rot=MatrixRotate(Vector3Normalize(axis),std::min(.40f,Vector3Angle(a,v)));
                auto about=MatrixMultiply(MatrixMultiply(MatrixTranslate(-pivot.x,-pivot.y,-pivot.z),rot),MatrixTranslate(pivot.x,pivot.y,pivot.z));
                for(int k=j;k<int(bones.size());++k){
                    int parent=k;while(parent>j)parent=bones[parent].parent;
                    if(parent==j)pose[k]=MatrixMultiply(pose[k],about);
                }
                end=Vector3Transform(end,about);
            }
        }
    }
    if(wingTips[0].joint<0&&wingTips[1].joint<0)return blend;
    auto skin=SkinTransforms(pose);
    std::vector<Vector3> triangles;
    Vector3 lateral{std::cos(d.yaw),0,-std::sin(d.yaw)};
    for(size_t root=0;root<bones.size();++root){
        if(bones[root].wingRoot!=int(root))continue;
        Vector3 hinge=Vector3Transform({},MatrixMultiply(pose[root],body));
        float widest=0;
        BoundingBox bounds{hinge,hinge};
        triangles.clear();
        for(size_t i=root;i<bones.size();++i){
            const auto& bone=bones[i];
            if(bone.wingRoot!=int(root))continue;
            auto m=MatrixMultiply(pose[i],body);
            for(size_t j=0;j<bone.vertices.size();++j){
                Vector3 p=!bone.ties.empty()&&bone.ties[j].first>=0?
                    Vector3Transform(SkinPanel(bone.ties[j],skin),body):Vector3Transform(bone.vertices[j].p,m);
                float span=Vector3DotProduct(Vector3Subtract(p,hinge),lateral);
                if(std::abs(span)>std::abs(widest))widest=span;
                triangles.push_back(p);
                bounds.min=Vector3Min(bounds.min,p);bounds.max=Vector3Max(bounds.max,p);
            }
        }
        DragonTerrainPatch terrain(world,bounds);
        if(terrain.Empty())continue;
        const float side=widest<0?-1.f:1.f;
        WingHinge joint{hinge,Vector3Scale(lateral,side)};
        float angle=0;
        for(size_t j=0;j+2<triangles.size();j+=3){
            auto hit=terrain.Contact(triangles[j],triangles[j+1],triangles[j+2],hinge.y,&joint);
            angle=std::max(angle,hit.angle);
        }
        if(angle<=0)continue;
        auto turn=MatrixRotate({-lateral.z,0,lateral.x},side*std::min(angle,1.45f));
        auto t=Vector3Subtract(hinge,transformDirection(hinge,turn));
        turn.m12=t.x;turn.m13=t.y;turn.m14=t.z;
        auto localTurn=MatrixMultiply(MatrixMultiply(body,turn),inverse);
        for(size_t i=root;i<bones.size();++i)if(bones[i].wingRoot==int(root))pose[i]=MatrixMultiply(pose[i],localTurn);
    }
    return blend;
}
DragonRenderer::Pose DragonRenderer::Mix(Pose a,Pose b,float u){
    return {Vector3Lerp(a.p,b.p,u),QuaternionSlerp(a.q,b.q,u),Vector3Lerp(a.s,b.s,u)};
}
std::vector<DragonRenderer::Pose> DragonRenderer::Rig::Sample(int index,float time,bool loop) const{
    std::vector<Pose> result;result.reserve(bones.size());
    for(auto& b:bones)result.push_back(b.rest);
    const auto& clip=clips[index];
    float u=loop?std::fmod(time,clip.duration)/clip.duration:std::clamp(time/clip.duration,0.f,1.f);
    if(loop&&u>1.f-1.e-6f)u=0;
    for(auto& tr:clip.tracks){
        float frame=u*(tr.frames.size()-1);
        auto i=std::min(size_t(frame),tr.frames.size()-1);
        auto value=DragonRenderer::Mix(tr.frames[i],tr.frames[std::min(i+1,tr.frames.size()-1)],frame-i);
        float seam=std::min(.14f,clip.duration*.12f);
        float close=loop?std::clamp(1-(1-u)*clip.duration/seam,0.f,1.f):0;
        result[tr.bone]=close>0?DragonRenderer::Mix(value,tr.frames.front(),close*close*(3-2*close)):value;
    }
    return result;
}
void DragonRenderer::Rig::AnimateFold(std::vector<Pose>& sample,DragonMotion motion,float clock,float amount) const{
    if(amount<=0||foldPose.empty())return;
    const auto state=int(motion);
    const float phase=2*PI*std::fmod(clock,clips[motions[state]].duration)/clips[motions[state]].duration;
    const bool stride=motion==DragonMotion::Walk||motion==DragonMotion::Run;
    const float amplitude=stride?(motion==DragonMotion::Run?.065f:.042f):motion==DragonMotion::Sleep?.017f:.030f;
    for(size_t k=0;k<foldPose.size();++k){
        const auto& [i,base]=foldPose[k];
        const auto& b=bones[i];
        // Transport the clip's local rotation relative to its first key onto the folded rig.
        // Limit large flight sweeps on the shorter folded lever without shifting knuckles.
        auto delta=QuaternionNormalize(QuaternionMultiply(QuaternionInvert(foldStart[state][k]),sample[i].q));
        if(delta.w<0)delta=QuaternionScale(delta,-1);
        float angle=2*std::acos(std::clamp(delta.w,0.f,1.f));
        float limit=std::lerp(.105f,.042f,b.rollSpan);
        if(angle>limit)delta=QuaternionSlerp(QuaternionIdentity(),delta,limit/angle);
        auto target=base;
        target.q=QuaternionMultiply(base.q,delta);
        if(int(i)==b.wingRoot){
            // A small pitch of the shoulder carries the wrist and membrane together,
            // including when this species has a static seated or sleeping clip.
            auto axis=Vector3Normalize(transformDirection({1,0,0},bones[b.parent].inverseBind));
            float sway=amplitude*std::sin(phase)*(stride?float(b.wingSide):1.f);
            target.q=QuaternionMultiply(QuaternionFromAxisAngle(axis,sway),target.q);
        }
        sample[i]=amount>=1?target:DragonRenderer::Mix(sample[i],target,amount);
    }
}
std::vector<Matrix> DragonRenderer::Rig::Skeleton(const Dragon& d) const{
    std::vector<Pose> pose;
    float total=0;
    for(size_t state=0;state<d.weights.size();++state){
        float weight=d.weights[state];
        if(weight<=.00001f)continue;
        auto motion=DragonMotion(state);
        float clock=d.wingClock;
        if(motion==DragonMotion::Walk||motion==DragonMotion::Run)clock=d.strideClock;
        if(motion==DragonMotion::Idle||motion==DragonMotion::Sit||motion==DragonMotion::Sleep)clock=d.phase;
        if(motion==DragonMotion::Flap||motion==DragonMotion::Climb||motion==DragonMotion::Takeoff||motion==DragonMotion::Hover||motion==DragonMotion::Land)
            clock*=clips[motions[state]].duration/clips[motions[int(DragonMotion::Flap)]].duration;
        int clip=motions[state];
        bool powered=motion==DragonMotion::Climb||motion==DragonMotion::Hover||motion==DragonMotion::Flap;
        float phase=d.wing/(2*PI);
        auto sample=powered&&wingCycles.contains(clip)?Wingbeat(clip,phase):Sample(clip,clock);
        const bool ground=motion==DragonMotion::Idle||motion==DragonMotion::Walk||motion==DragonMotion::Run
                          ||motion==DragonMotion::Sleep||motion==DragonMotion::Sit;
        const float tuck=std::clamp(d.diveTuck.angle,0.f,1.f);
        if(motion==DragonMotion::Dive&&clip!=motions[int(DragonMotion::Glide)]){
            auto glide=Sample(motions[int(DragonMotion::Glide)],clock);
            AnimateFold(sample,motion,clock,1);
            for(size_t i=0;i<sample.size();++i)if(bones[i].flightWing)sample[i]=Mix(glide[i],sample[i],foldPose.empty()?0.f:tuck);
        }else{
            AnimateFold(sample,motion,clock,ground?1.f:tuck);
        }
        if(motion==DragonMotion::Takeoff||motion==DragonMotion::Land){
            float air=motion==DragonMotion::Land?(d.y-d.landingY)/(2.1f*d.Size()):
                      d.travel==DragonTravel::Climbing?(Dragon::ClimbTime-d.travelTime)/.75f:1.f;
            if(d.travel==DragonTravel::Ground)air=0;
            air=std::clamp(air,0.f,1.f);air=air*air*(3-2*air);
            const bool running=motion==DragonMotion::Takeoff&&d.runningLaunch;
            const bool stepping=motion==DragonMotion::Land&&std::hypot(d.vx,d.vz)>.55f;
            auto planted=running||stepping?Sample(motions[int(running?DragonMotion::Run:DragonMotion::Walk)],d.strideClock):
                                           Sample(motions[int(DragonMotion::Idle)],d.phase);
            if(running){
                float lift=std::clamp((d.y-d.landingY)/d.Size()-.35f,0.f,1.f);
                air=lift*lift*(3-2*lift);
            }
            int flap=motions[int(DragonMotion::Flap)];
            auto stroke=wingCycles.contains(flap)?Wingbeat(flap,phase):Sample(flap,clock);
            for(size_t i=0;i<sample.size();++i)
                sample[i]=bones[i].flightWing?stroke[i]:Mix(planted[i],sample[i],air);
        }
        total+=weight;
        if(pose.empty())pose=std::move(sample);
        else for(size_t i=0;i<pose.size();++i)pose[i]=Mix(pose[i],sample[i],weight/total);
    }
    float beatWeight=0;
    for(auto motion:{DragonMotion::Flap,DragonMotion::Takeoff,DragonMotion::Land,DragonMotion::Climb,DragonMotion::Hover})
        beatWeight+=d.weights[int(motion)];
    float fold=beatWeight*.22f*std::max(0.f,-std::sin(d.wing));
    if(fold>0)for(const auto& [joint,rest]:foldedFingers){
        auto& q=pose[joint].q;
        float angle=2*std::acos(std::min(1.f,std::abs(q.x*rest.x+q.y*rest.y+q.z*rest.z+q.w*rest.w)));
        q=QuaternionSlerp(q,rest,std::min(fold,.68f/std::max(.001f,angle)));
    }
    if(d.flare.angle>.001f&&!spreadPose.empty()){
        const float load=std::clamp(d.flare.angle,0.f,1.f)*(1.f-d.weights[int(DragonMotion::Hover)]);
        auto hover=Sample(motions[int(DragonMotion::Hover)],d.wingClock);
        float flex=.12f+.34f*d.weights[int(DragonMotion::Land)];
        for(size_t i=0;i<bones.size();++i){
            const auto& bone=bones[i];
            if(bone.flightWing)pose[i]=Mix(pose[i],Mix(spreadPose[i],hover[i],flex),load);
            else if(d.travel==DragonTravel::Cruising&&!bone.tailBranch&&bone.drive!=JointDrive::Fin)
                pose[i].q=QuaternionSlerp(pose[i].q,hover[i].q,load);
        }
    }
    int action=gestures[int(d.gesture)];
    if(action>=0){
        const auto& clip=clips[action];
        float end=std::min(3.8f,std::max(.8f,clip.duration));
        float weight=std::clamp(std::min(d.gestureTime/.15f,(end-d.gestureTime)/.22f),0.f,1.f);
        if(weight>0){
            auto overlay=Sample(action,d.gestureTime,false);
            for(auto& track:clip.tracks){
                size_t i=track.bone;
                const auto& bone=bones[i];
                if(bone.drive==JointDrive::Fin||bone.membrane)continue;
                const auto& rest=bone.rest;
                pose[i].p=Vector3Add(pose[i].p,Vector3Scale(Vector3Subtract(overlay[i].p,rest.p),weight));
                auto delta=QuaternionMultiply(QuaternionInvert(rest.q),overlay[i].q);
                pose[i].q=QuaternionNormalize(QuaternionMultiply(pose[i].q,QuaternionSlerp(QuaternionIdentity(),delta,weight)));
            }
        }
    }
    if(plasmaJaw>=0&&d.PlasmaJaw()>0)
        pose[plasmaJaw].q=QuaternionSlerp(pose[plasmaJaw].q,openJaw,d.PlasmaJaw());
    float tucked=wingTuck(d);
    const float wingLoad=d.wingLoad.angle*(foldPose.empty()?1.f:1.f-.76f*tucked);
    const float curl=d.wingRoll.Extent();
    if(curl>.0001f){
        for(const auto& key:rollPose){
            const float follow=d.wingRoll.At(bones[key.joint].rollSpan);
            pose[key.joint]=Mix(pose[key.joint],key.sides[follow>0],std::abs(follow));
        }
        tucked*=1.f-curl;
    }
    std::vector<Matrix> skeleton(pose.size());
    for(size_t i=0;i<pose.size();++i){
        const auto& p=pose[i];
        const auto& b=bones[i];
        Matrix m=MatrixMultiply(MatrixScale(p.s.x,p.s.y,p.s.z),QuaternionToMatrix(p.q));
        m.m12=p.p.x;m.m13=p.p.y;m.m14=p.p.z;
        Matrix global=b.parent<0?m:MatrixMultiply(m,skeleton[b.parent]);
        float yaw=0,pitch=0,roll=0;
        const auto& gaze=b.rightHead?d.rightGaze:d.gaze;
        switch(b.drive){
        case JointDrive::Neck:
            yaw=b.weight*gaze.neckYaw.angle;pitch=b.weight*gaze.neckPitch.angle;break;
        case JointDrive::Head:
            yaw=std::clamp(gaze.lookYaw.angle-b.weight*gaze.neckYaw.angle,-.74f,.74f);
            pitch=std::clamp(gaze.lookPitch.angle-b.weight*gaze.neckPitch.angle,-.45f,.50f);
            roll=std::clamp(d.lookRoll.angle-std::sin(d.bank)*.38f,-.30f,.30f);break;
        case JointDrive::Fin:{
            if(!b.fin.hinge)break;
            const float spread=std::clamp(1.55f*d.finSpread.angle*(1.f+.20f*b.weight*std::sin(d.bank)),0.f,1.f);
            Matrix fan=MatrixIdentity();
            fan.m0=std::lerp(.16f,1.f,spread);
            fan.m2=b.fin.rearSweep*(1.f-fan.m0);
            const float tilt=spread*std::clamp(d.bank*.19f+b.weight*d.wingLoad.angle*.27f,-.22f,.22f);
            fan=MatrixMultiply(fan,MatrixRotateZ(tilt));
            auto hinge=MatrixMultiply(MatrixMultiply(b.fin.bindAxes,fan),b.inverseBind);
            hinge.m12=hinge.m13=hinge.m14=0;
            global=MatrixMultiply(hinge,global);break;
        }
        case JointDrive::Tail:break;
        case JointDrive::Leg:
            pitch=-d.legDrag.angle*b.weight;roll=-.28f*std::sin(d.bank)*b.weight;break;
        case JointDrive::Wing:
            roll=(1.f-std::abs(d.wingRoll.At(b.rollSpan)))*wingLoad*b.weight;break;
        case JointDrive::Fixed:break;
        }
        if(b.flightWing){
            const bool right=bones[b.wingRoot].wingSide>0;
            // Parent rotation is already inherited. Add only the difference at
            // this hinge so helper joints and the membrane do not accumulate twist.
            const float parentBend=b.wingRoot==int(i)?0.f:d.wingRoll.Deflection(right,bones[b.parent].rollSpan);
            roll+=d.wingRoll.Deflection(right,b.rollSpan)-parentBend;
        }
        if(foldPose.empty()&&tucked>.001f&&b.tuckJoint){
            const int chest=bones[b.wingRoot].parent;
            const Matrix torso=MatrixMultiply(bones[chest].inverseBind,skeleton[chest]);
            const Matrix inTorso=MatrixMultiply(global,MatrixInvert(torso));
            auto axis=transformDirection(b.foldTip,inTorso);
            const bool root=b.wingRoot==int(i);
            const float target=root?(bones[b.wingRoot].wingSide*.20f):b.foldBearing;
            float sweep=std::remainder(target-std::atan2(axis.x,axis.z),2*PI);
            if(root)sweep=std::clamp(sweep,-.92f,.92f);
            const auto hinge=Vector3Normalize(transformDirection({0,1,0},torso));
            const Vector3 pivot{global.m12,global.m13,global.m14};
            global=MatrixMultiply(global,MatrixRotate(hinge,tucked*sweep));
            global.m12=pivot.x;global.m13=pivot.y;global.m14=pivot.z;
        }
        if(yaw!=0||pitch!=0||roll!=0){
            Vector3 pivot{global.m12,global.m13,global.m14};
            global=MatrixMultiply(global,MatrixRotateXYZ({pitch,yaw,roll}));
            global.m12=pivot.x;global.m13=pivot.y;global.m14=pivot.z;
        }
        skeleton[i]=global;
    }
    if(foldPose.empty()&&tucked>.001f)KeepRailsOutside(skeleton,tucked);
    const float trim=d.brakePosture*(1.f-d.weights[int(DragonMotion::Hover)]);
    if(trim>.001f){
        // Some hover clips already pitch the chest nearly 50 degrees. Compress
        // that authored pitch around the chest while the rider holds the air brake.
        Vector3 facing{};
        for(const auto& box:torsoBoxes){
            auto span=Vector3Subtract(box.bounds.max,box.bounds.min);
            auto m=MatrixMultiply(bones[box.joint].inverseBind,skeleton[box.joint]);
            facing=Vector3Add(facing,Vector3Scale(Vector3Normalize({-m.m8,-m.m9,-m.m10}),span.x*span.y*span.z));
        }
        const float native=std::atan2(facing.y,std::hypot(facing.x,facing.z));
        if(native>.15f){
            float target=.15f+.16f*std::tanh((native-.15f)/.16f);
            Matrix rotation=MatrixRotateX((target-native)*trim);
            auto center=TorsoCenter(skeleton);
            auto offset=Vector3Subtract(center,Vector3Transform(center,rotation));
            rotation.m12=offset.x;rotation.m13=offset.y;rotation.m14=offset.z;
            for(auto& joint:skeleton)joint=MatrixMultiply(joint,rotation);
        }
    }
    if(d.bank!=0){
        // The world transform applies bank before pitch and heading. Translate
        // the pose by R^-1*c - c so the combined turn is about the posed torso.
        const auto center=TorsoCenter(skeleton);
        const auto offset=Vector3Subtract(Vector3Transform(center,MatrixRotateZ(-d.bank)),center);
        for(auto& joint:skeleton){
            joint.m12+=offset.x;
            joint.m13+=offset.y;
        }
    }
    return skeleton;
}

Vector3 DragonRenderer::Rig::TorsoCenter(const std::vector<Matrix>& pose) const{
    Vector3 sum{};
    float total=0;
    for(const auto& box:torsoBoxes){
        const auto& joint=pose[box.joint];
        const auto span=Vector3Subtract(box.bounds.max,box.bounds.min);
        const float volume=span.x*span.y*span.z*std::abs(MatrixDeterminant(joint));
        const auto middle=Vector3Lerp(box.bounds.min,box.bounds.max,.5f);
        sum=Vector3Add(sum,Vector3Scale(Vector3Transform(middle,joint),volume));
        total+=volume;
    }
    return total>0?Vector3Scale(sum,1.f/total):Vector3{};
}

void DragonRenderer::Rig::KeepRailsOutside(std::vector<Matrix>& pose,float tucked) const{
    if(torsoBoxes.empty())return;
    for(const auto& [shoulder,rails]:wingRails){
        const int parent=bones[shoulder].parent;
        if(parent<0)continue;
        // Measure in the torso frame so idle breathing and banking move the
        // envelope with the dragon. Both sides hinge at their original socket.
        Matrix frame=pose[parent],inverse=MatrixInvert(frame);
        auto local=MatrixMultiply(pose[shoulder],inverse);
        Vector3 pivot{local.m12,local.m13,local.m14};
        float side=pivot.x<0?-1.f:1.f;
        std::vector<BoundingBox> boxes;
        for(const auto& part:torsoBoxes){
            const auto& b=part.bounds;
            Matrix transform=MatrixMultiply(pose[part.joint],inverse);
            auto first=Vector3Transform(b.min,transform);
            BoundingBox box{first,first};
            for(int corner=1;corner<8;++corner){
                auto p=Vector3Transform({corner&1?b.max.x:b.min.x,corner&2?b.max.y:b.min.y,corner&4?b.max.z:b.min.z},transform);
                box.min=Vector3Min(box.min,p);box.max=Vector3Max(box.max,p);
            }
            boxes.push_back(box);
        }
        struct Probe {Vector3 offset;float radius;};
        std::vector<Probe> points;points.reserve(rails.size());
        int previousJoint=-1;Matrix toFrame{};
        for(const auto& rail:rails){
            if(rail.joint!=previousJoint){previousJoint=rail.joint;toFrame=MatrixMultiply(pose[previousJoint],inverse);}
            auto delta=Vector3Subtract(Vector3Transform(rail.p,toFrame),pivot);
            // The shoulder cap is socketed in the torso by design.
            if(Vector3LengthSqr(delta)<.18f*.18f)continue;
            points.push_back({delta,rail.radius});
        }
        auto cost=[&](float angle,float bank=0.f){
            float sn=std::sin(angle),cs=std::cos(angle),sb=std::sin(bank),cb=std::cos(bank),worst=0,total=0;
            for(const auto& probe:points){
                const auto& v=probe.offset;
                float across=cs*v.x+sn*v.z;
                float x=pivot.x+cb*across-sb*v.y,y=pivot.y+sb*across+cb*v.y,z=pivot.z-sn*v.x+cs*v.z;
                for(const auto& b:boxes){
                    float inside=std::min({side>0?b.max.x-x:x-b.min.x,y-b.min.y,b.max.y-y,z-b.min.z,b.max.z-z});
                    float depth=std::max(0.f,inside+probe.radius+.014f);
                    worst=std::max(worst,depth);total+=depth*depth;
                }
            }
            return worst*worst+total/std::max(size_t(1),points.size())+.002f*(angle*angle+bank*bank);
        };
        float best=cost(0),angle=0;
        if(best<.0004f)continue;
        for(float step:{.12f,.025f}){
            float center=angle;
            int count=step>.1f?9:4;
            for(int k=-count;k<=count;++k){
                if(!k)continue;
                float candidate=center+k*step,value=cost(candidate);
                if(value<best){best=value;angle=candidate;}
            }
        }
        // A sleeping dragon can roll its upper arm against a flank. A small
        // elevation correction clears the edge that yaw alone cannot release.
        float bank=0;
        for(float candidate:{-.12f,-.06f,.06f,.12f}){
            float value=cost(angle,candidate);
            if(value<best){best=value;bank=candidate;}
        }
        if(std::abs(angle)+std::abs(bank)<.001f)continue;
        auto turn=MatrixMultiply(MatrixRotateY(tucked*angle),MatrixRotateZ(tucked*bank));
        auto translation=Vector3Subtract(pivot,transformDirection(pivot,turn));
        turn.m12=translation.x;turn.m13=translation.y;turn.m14=translation.z;
        auto correction=MatrixMultiply(MatrixMultiply(inverse,turn),frame);
        for(size_t i=shoulder;i<bones.size();++i)
            if(bones[i].wingRoot==shoulder)pose[i]=MatrixMultiply(pose[i],correction);

        // Move the knuckles with the cleared arm. Counter-rotate the whole fan
        // equally about its individual knuckles so it stays folded along the flank.
        struct Finger {int joint;Vector3 hinge;std::vector<Probe> samples;};
        std::vector<Finger> fingers;
        for(const auto& rail:rails){
            const auto& bone=bones[rail.joint];
            if(!bone.tuckJoint||rail.joint==shoulder)continue;
            if(fingers.empty()||fingers.back().joint!=rail.joint){
                toFrame=MatrixMultiply(pose[rail.joint],inverse);
                fingers.push_back({rail.joint,{toFrame.m12,toFrame.m13,toFrame.m14},{}});
            }
            fingers.back().samples.push_back({transformDirection(rail.p,toFrame),rail.radius});
        }
        if(fingers.empty())continue;
        Matrix restore=MatrixIdentity();
        float least=1.e10f;
        for(int n=8;n>=0;--n){
            const float fraction=tucked*n/8.f;
            auto test=MatrixMultiply(MatrixRotateZ(-bank*fraction),MatrixRotateY(-angle*fraction));
            float depth=0;
            for(const auto& finger:fingers)for(const auto& sample:finger.samples){
                auto p=Vector3Add(finger.hinge,transformDirection(sample.offset,test));
                for(const auto& box:boxes){
                    float inside=std::min({side>0?box.max.x-p.x:p.x-box.min.x,p.y-box.min.y,
                                           box.max.y-p.y,p.z-box.min.z,box.max.z-p.z});
                    depth=std::max(depth,inside+sample.radius+.012f);
                }
            }
            if(depth<least){restore=test;least=depth;}
            if(depth<=.001f)break;
        }
        for(const auto& finger:fingers){
            auto r=restore;
            auto shift=Vector3Subtract(finger.hinge,transformDirection(finger.hinge,r));
            r.m12=shift.x;r.m13=shift.y;r.m14=shift.z;
            auto about=MatrixMultiply(MatrixMultiply(inverse,r),frame);
            for(size_t i=finger.joint;i<bones.size();++i){
                if(bones[i].wingRoot!=shoulder)continue;
                int driver=int(i);
                while(driver!=shoulder&&!bones[driver].tuckJoint)driver=bones[driver].parent;
                if(driver==finger.joint)pose[i]=MatrixMultiply(pose[i],about);
            }
        }
    }
}
static Matrix DragonTransform(const Dragon& d){
    float scale=d.Size();
    Matrix base=MatrixMultiply(MatrixScale(scale,scale,scale),MatrixRotateZ(d.bank));
    base=MatrixMultiply(MatrixMultiply(base,MatrixRotateX(d.pitch)),MatrixRotateY(d.yaw));
    return MatrixMultiply(base,MatrixTranslate(d.x,d.y,d.z));
}
bool DragonRenderer::BodyFitsAt(const VoxelWorld& world,const Dragon& d,float x,float y,float z){
    float radius=d.BodyRadius();
    DragonTerrainPatch terrain(world,{{x-radius,y,z-radius},{x+radius,y+d.BodyHeight(),z+radius}});
    if(terrain.Empty())return true;
    auto& probe=bodyProbe_;
    if(probe.id!=d.id||probe.age!=d.age||probe.breed!=d.breed){
        auto& rig=rigs_[d.breed];
        if(rig.bones.empty())rig.Load(d.breed);
        auto found=instances_.find(d.id);
        const bool recent=found!=instances_.end()&&found->second.breed==d.breed&&
            found->second.lastPose.size()==rig.bones.size()&&d.age>=found->second.poseAge&&d.age-found->second.poseAge<=.16;
        std::vector<Matrix> unseenPose;
        if(!recent)unseenPose=rig.Skeleton(d);
        const auto& pose=recent?found->second.lastPose:unseenPose;
        Matrix body=DragonTransform(d);body.m12=body.m13=body.m14=0;
        probe.triangles.clear();
        for(size_t i=0;i<rig.bones.size();++i){
            const auto& bone=rig.bones[i];
            // These articulated extremities yield locally to the ground in GroundContact and DragonTail.
            if(bone.flightWing||bone.tailBranch||bone.drive==JointDrive::Fin)continue;
            auto m=MatrixMultiply(pose[i],body);
            for(auto& v:bone.vertices)probe.triangles.push_back(Vector3Transform(v.p,m));
        }
        probe.age=d.age;probe.id=d.id;probe.breed=d.breed;
    }
    Vector3 at{x,y,z};
    for(size_t i=0;i+2<probe.triangles.size();i+=3){
        auto a=Vector3Add(probe.triangles[i],at),b=Vector3Add(probe.triangles[i+1],at),c=Vector3Add(probe.triangles[i+2],at);
        if(terrain.Contact(a,b,c,1.e10f).lift>0)return false;
    }
    return true;
}
DragonRenderer::RiderSockets DragonRenderer::RidingSockets(const VoxelWorld& world,const Dragon& d){
    const auto& skeleton=PrepareBody(d,nullptr,0,&world).lastPose;
    auto& rig=rigs_[d.breed];
    auto body=DragonTransform(d);
    if(rig.saddle<0||rig.head<0)throw std::runtime_error("Missing dragon riding sockets");
    const auto& saddle=rig.bones[rig.saddle];
    const int carrier=saddle.parent>=0?saddle.parent:rig.saddle;
    auto frame=MatrixMultiply(MatrixMultiply(rig.bones[carrier].inverseBind,skeleton[carrier]),body);
    auto restTop=Vector3Transform(rig.saddleTop,MatrixInvert(saddle.inverseBind));
    auto center=Vector3Transform(restTop,frame);
    auto facing=Vector3Normalize(transformDirection({0,0,1},frame));
    auto side=Vector3Normalize(Vector3CrossProduct(transformDirection({0,1,0},frame),facing));
    auto up=Vector3CrossProduct(facing,side);
    Matrix seat=MatrixIdentity();
    seat.m0=side.x;seat.m1=side.y;seat.m2=side.z;
    seat.m4=up.x;seat.m5=up.y;seat.m6=up.z;
    seat.m8=facing.x;seat.m9=facing.y;seat.m10=facing.z;
    seat.m12=center.x;seat.m13=center.y;seat.m14=center.z;
    RiderSockets result{seat,{},Vector3Transform(rig.TorsoCenter(skeleton),body)};
    for(int i=0;i<2;++i){
        int joint=i&&rig.otherHead>=0?rig.otherHead:rig.head;
        auto& head=rig.bones[joint];
        Vector3 cheek{.20f,.04f,-.29f};
        if(head.vertices.size()>=36){
            auto lo=head.vertices.front().p,hi=lo;
            for(int j=1;j<36;++j){lo=Vector3Min(lo,head.vertices[j].p);hi=Vector3Max(hi,head.vertices[j].p);}
            cheek={i?hi.x:lo.x,std::lerp(lo.y,hi.y,.42f),std::lerp(lo.z,hi.z,.3f)};
        }else if(!i)cheek.x=-cheek.x;
        result.bridle[i]=Vector3Transform(cheek,MatrixMultiply(skeleton[joint],body));
    }
    return result;
}

std::optional<Vector3> DragonRenderer::HeadLabel(const Dragon& d) const{
    auto instance=instances_.find(d.id);
    auto model=rigs_.find(d.breed);
    if(instance==instances_.end()||instance->second.breed!=d.breed||model==rigs_.end())return {};
    const auto& rig=model->second;
    const auto& pose=instance->second.lastPose;
    if(rig.head<0||pose.size()!=rig.bones.size())return {};
    const auto& vertices=rig.bones[rig.head].vertices;
    if(vertices.size()<36)return {};
    // The first cube is the skull. Use its crown in bone space so the dot follows head motion.
    Vector3 lo=vertices.front().p,hi=lo;
    for(int i=1;i<36;++i){lo=Vector3Min(lo,vertices[i].p);hi=Vector3Max(hi,vertices[i].p);}
    Vector3 crown{(lo.x+hi.x)*.5f,hi.y,(lo.z+hi.z)*.5f};
    return Vector3Transform(crown,MatrixMultiply(pose[rig.head],DragonTransform(d)));
}
std::optional<MobView> DragonRenderer::Eyes(const Dragon& d,bool second) const{
    auto it=instances_.find(d.id);auto model=rigs_.find(d.breed);
    if(it==instances_.end()||model==rigs_.end()||it->second.breed!=d.breed||d.age-it->second.poseAge>.2)return {};
    const auto& rig=model->second;const auto& pose=it->second.lastPose;
    int head=second?rig.otherHead:rig.head;
    if(head<0||pose.size()!=rig.bones.size())return {};
    Matrix body=DragonTransform(d),m=MatrixMultiply(pose[head],body);
    Vector3 origin{m.m12,m.m13,m.m14};
    const auto& sockets=rig.eyes[second?1:0];
    if(!sockets.empty()){
        origin={};
        for(int joint:sockets)origin=Vector3Add(origin,Vector3Transform(rig.joints[joint].center,MatrixMultiply(pose[joint],body)));
        origin=Vector3Scale(origin,1.f/sockets.size());
    }
    auto facing=Vector3Normalize(transformDirection(transformDirection({0,0,-1},rig.bones[head].inverseBind),m));
    return MobView{{origin.x,origin.y,origin.z},{facing.x,facing.y,facing.z}};
}
Vector3 DragonRenderer::BreathSocket(const Dragon& d){
    auto& rig=rigs_[d.breed];
    if(rig.bones.empty())rig.Load(d.breed);
    auto body=DragonTransform(d);
    if(rig.muzzle<0)return Vector3Transform({0,1.15f,-2.2f},body);
    auto skeleton=rig.Skeleton(d);
    auto mouth=Vector3Transform({0,-.045f,-.24f},MatrixMultiply(skeleton[rig.muzzle],body));
    auto it=instances_.find(d.id);
    if(it!=instances_.end())mouth.y+=it->second.groundLift;
    return mouth;
}
std::vector<DragonRenderer::CrestTip> DragonRenderer::Crest(const Dragon& d) const{
    const auto it=instances_.find(d.id);
    const auto rig=rigs_.find(d.breed);
    if(it==instances_.end()||rig==rigs_.end()||it->second.breed!=d.breed||it->second.lastPose.empty())return {};
    auto body=DragonTransform(d);
    std::vector<CrestTip> tips;tips.reserve(rig->second.crest.size());
    // Lead the discharge from the articulated tip towards the first dorsal scale.
    for(int i=int(rig->second.bones.size())-1;i>=0;--i){
        const auto& bone=rig->second.bones[i];
        if(bone.drive!=JointDrive::Tail||bone.name=="tail1")continue;
        auto m=MatrixMultiply(it->second.lastPose[i],body);
        tips.push_back({Vector3Transform({0,.10f,0},m),Vector3Normalize({m.m4,m.m5,m.m6})});
    }
    for(const auto& scale:rig->second.crest){
        auto transform=MatrixMultiply(it->second.lastPose[scale.joint],body);
        tips.push_back({Vector3Transform(scale.tip,transform),Vector3Normalize({transform.m4,transform.m5,transform.m6})});
    }
    return tips;
}
bool DragonRenderer::Touches(const Dragon& d,const ItemContact& item) const{
    auto it=instances_.find(d.id);
    return it!=instances_.end()&&item.Touches(it->second.mesh,DragonTransform(d));
}
std::optional<RayCollision> DragonRenderer::Intersect(const Dragon& d,Ray ray) const{
    auto it=instances_.find(d.id);
    if(it==instances_.end()||!it->second.mesh.vaoId)return std::nullopt;
    Matrix transform=DragonTransform(d),inverse=MatrixInvert(transform);
    auto localOrigin=Vector3Transform(ray.position,inverse);
    auto localEnd=Vector3Transform(Vector3Add(ray.position,ray.direction),inverse);
    if(!GetRayCollisionBox({localOrigin,Vector3Normalize(Vector3Subtract(localEnd,localOrigin))},it->second.bounds).hit)return RayCollision{};
    return GetRayCollisionMesh(ray,it->second.mesh,transform);
}
void DragonRenderer::UpdateCorpses(const VoxelWorld& world,const GoblinRagdoll::Contacts* contacts){
    std::erase_if(corpses_,[&](const auto& pair){
        return std::none_of(world.dragonCorpses.begin(),world.dragonCorpses.end(),[&](const auto& c){return c.pose.id==pair.first;});
    });
    for(const auto& c:world.dragonCorpses){
        const auto& d=c.pose;
        auto [it,fresh]=corpses_.try_emplace(d.id);
        if(fresh){
            auto& rig=rigs_[d.breed];if(rig.bones.empty())rig.Load(d.breed);
            auto instance=instances_.find(d.id);
            auto skeleton=instance!=instances_.end()&&instance->second.breed==d.breed&&!instance->second.lastPose.empty()
                ?instance->second.lastPose:rig.Skeleton(d);
            auto base=DragonTransform(d);
            for(auto& bone:skeleton)bone=MatrixMultiply(bone,base);
            it->second.BeginRig({d.x,d.y,d.z},{d.vx,d.vy,d.vz},rig.joints,skeleton,d.Size());
            if(instance!=instances_.end())instance->second.phase=-1;
        }
        it->second.Update(world,c.age,c.restTime,6.f*d.Size(),contacts);
    }
}
Vector3 DragonRenderer::CorpseCenter(uint32_t id) const{
    auto m=corpses_.at(id).pose.front();return {m.m12,m.m13,m.m14};
}
void DragonRenderer::DrawCorpse(const DragonCorpse& c,Material terrain){
    DrawBody(c.pose,terrain,&corpses_.at(c.pose.id).pose,c.age,nullptr);
}
void DragonRenderer::Draw(const Dragon& d,Material terrain,const VoxelWorld& world){DrawBody(d,terrain,nullptr,0,&world);}
void DragonRenderer::Instance::TraceWings(const Rig& rig,const Dragon& d,Matrix body,float airspeed,float cruise,bool reset){
    Vector3 origin{d.x,d.y,d.z};
    if(reset||Vector3DistanceSqr(origin,trailOrigin)>14.f*14.f){trail.clear();emitting=false;}
    trailOrigin=origin;
    std::erase_if(trail,[&](const WingTrace& point){return d.age-point.time>=trailLifetime;});
    const float onset=std::max(13.f,1.55f*cruise);
    const float strength=std::clamp((airspeed-onset)/6.f,0.f,1.f);
    if(d.travel==DragonTravel::Ground||strength<=0||rig.wingTips[0].vertex<0||rig.wingTips[1].vertex<0){
        emitting=false;return;
    }
    WingTrace point{d.age,{},strength,!emitting||trail.empty()};
    for(int side=0;side<2;++side){
        const float* p=mesh.vertices+3*rig.wingTips[side].vertex;
        point.tips[side]=Vector3Transform({p[0],p[1],p[2]},body);
    }
    // Keep the newest point on the visible mesh at every frame, storing history at 30 Hz.
    if(emitting&&trail.size()>=2&&!trail.back().start&&trail.back().time-trail[trail.size()-2].time<1./30)
        trail.back()=point;
    else trail.push_back(point);
    emitting=true;
}

void DragonRenderer::DrawWingTrails(const VoxelWorld& world,Camera3D camera) const{
    bool drawing=false;
    auto vertex=[](Vector3 p,unsigned char alpha){
        rlColor4ub(208,230,242,alpha);rlTexCoord2f(.5f,.5f);rlVertex3f(p.x,p.y,p.z);
    };
    for(const auto& d:world.dragons){
        if(Vector3DistanceSqr(camera.position,{d.x,d.y,d.z})>140.f*140.f)continue;
        auto it=instances_.find(d.id);
        if(it==instances_.end())continue;
        const auto& trail=it->second.trail;
        if(trail.size()<2||d.age-trail.back().time>=trailLifetime)continue;
        if(!drawing){
            rlDrawRenderBatchActive();rlDisableDepthMask();rlDisableBackfaceCulling();
            rlSetTexture(rlGetTextureIdDefault());rlBegin(RL_TRIANGLES);drawing=true;
        }
        for(int side=0;side<2;++side){
            Vector3 last{},lastOffset{};unsigned char lastAlpha=0;
            for(size_t i=0;i<trail.size();++i){
                const auto& sample=trail[i];
                const auto p=sample.tips[side];
                const bool begin=i==0||sample.start;
                Vector3 next=i+1<trail.size()&&!trail[i+1].start?trail[i+1].tips[side]:p;
                auto tangent=Vector3Subtract(next,begin?p:last);
                auto normal=Vector3Normalize(Vector3CrossProduct(tangent,Vector3Subtract(camera.position,p)));
                if(!begin&&Vector3DotProduct(normal,lastOffset)<0)normal=Vector3Negate(normal);
                float life=std::clamp(1.f-float(d.age-sample.time)/trailLifetime,0.f,1.f);
                auto offset=Vector3Scale(normal,d.Size()*(.06f+.10f*(1-life))*(.6f+.4f*sample.strength));
                unsigned char alpha=begin?0:static_cast<unsigned char>(188*life*life*sample.strength);
                if(!begin){
                    for(float sign:{-1.f,1.f}){
                        auto edge=Vector3Add(p,Vector3Scale(offset,sign));
                        auto oldEdge=Vector3Add(last,Vector3Scale(lastOffset,sign));
                        vertex(last,lastAlpha);vertex(oldEdge,0);vertex(edge,0);
                        vertex(last,lastAlpha);vertex(edge,0);vertex(p,alpha);
                    }
                }
                last=p;lastOffset=offset;lastAlpha=alpha;
            }
        }
    }
    if(drawing){rlEnd();rlSetTexture(0);rlDrawRenderBatchActive();rlEnableBackfaceCulling();rlEnableDepthMask();}
}

DragonRenderer::Instance& DragonRenderer::PrepareBody(const Dragon& d,const GoblinPose* dead,float age,const VoxelWorld* world){
    auto& rig=rigs_[d.breed];
    if(rig.bones.empty())rig.Load(d.breed);
    auto& inst=instances_[d.id];auto& mesh=inst.mesh;
    if(inst.breed!=d.breed){
        if(mesh.vaoId)UnloadMesh(mesh);
        inst={};inst.breed=d.breed;
        mesh.vertexCount=rig.vertices;mesh.triangleCount=mesh.vertexCount/3;
        mesh.vertices=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector3)));
        mesh.normals=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector3)));
        mesh.texcoords=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector2)));
        mesh.colors=static_cast<unsigned char*>(MemAlloc(mesh.vertexCount*4));
        std::memset(mesh.colors,255,mesh.vertexCount*4);
        for(size_t i=0;i<rig.crest.size();++i){
            auto phase=static_cast<unsigned char>(190*i/rig.crest.size());
            for(int k=0;k<36;++k)mesh.colors[4*(rig.crest[i].first+k)+3]=phase;
        }
        inst.panels.resize(rig.bones.size());
        int index=0;
        for(auto& b:rig.bones)for(auto& v:b.vertices)std::memcpy(mesh.texcoords+2*index++,&v.uv,sizeof(v.uv));
    }
    float sampleTime=dead?age:d.phase;
    if(inst.phase!=sampleTime||inst.flex!=d.flex||inst.motion!=d.motion||(!dead&&inst.poseAge!=d.age)){
        auto body=DragonTransform(d);
        float dt=inst.poseAge<0?0.f:float(d.age-inst.poseAge);
        bool reset=dt<=0||dt>.35f;
        auto wind=world?world->AirVelocity(d.x,d.y,d.z):std::array<float,3>{};
        float planted=0;
        if(!dead){
            inst.lastPose=rig.Skeleton(d);
            planted=rig.GroundContact(d,*world,body,inst.lastPose);
            inst.tail.Step(inst.lastPose,rig.tailSockets,body,{d.x,d.y,d.z},{wind[0],wind[1],wind[2]},d.age,d.Size(),*world,
                           d.travel==DragonTravel::Cruising,d.flare.angle);
        }
        const auto& skeleton=dead?*dead:inst.lastPose;
        const auto localUp=dead?Vector3{}:transformDirection({0,1,0},MatrixInvert(body));
        int index=0;
        float freeFlex=dead?d.flex*std::max(0.f,1.f-age*4):0;
        auto meshPose=[&](size_t i){
            auto matrix=skeleton[i];
            if(dead){matrix.m12-=d.x;matrix.m13-=d.y;matrix.m14-=d.z;}
            return matrix;
        };
        auto skin=rig.SkinTransforms(skeleton);
        const float membraneTravel=rig.foldPose.empty()?1.f:1.f-.75f*wingTuck(d);
        if(dead)for(auto& m:skin){m.m12-=d.x;m.m13-=d.y;m.m14-=d.z;}
        for(size_t i=0;i<skeleton.size();++i){
            const auto& b=rig.bones[i];
            auto matrix=meshPose(i);
            const auto normalMatrix=b.drive==JointDrive::Fin?MatrixTranspose(MatrixInvert(matrix)):matrix;
            Matrix finBend{};
            if(b.fin.tip>=0){
                auto expected=MatrixMultiply(b.fin.tipFromParent,meshPose(b.parent));
                finBend=MatrixMultiply(MatrixInvert(expected),meshPose(b.fin.tip));
            }
            float bend=freeFlex;
            if(!dead&&b.membrane){
                auto tip=b.panelProbe>=0?rig.SkinPanel(b.ties[b.panelProbe],skin):Vector3Transform(b.panelTip,matrix);
                auto& panel=inst.panels[i];
                if(reset)panel.bend={};
                else{
                    float stroke=(tip.y-panel.last.y)/dt;
                    float gust=std::clamp(wind[0]*std::sin(d.yaw)+wind[2]*std::cos(d.yaw),-6.f,6.f);
                    float air=1-d.weights[int(DragonMotion::Idle)]-d.weights[int(DragonMotion::Walk)]-d.weights[int(DragonMotion::Sit)]-d.weights[int(DragonMotion::Sleep)];
                    float target=std::clamp(-stroke*.28f+air*(.17f+.035f*gust)-.05f,-1.f,1.f);
                    panel.bend.Track(target,15.f,dt);
                }
                panel.last=tip;bend=membraneTravel*panel.bend.angle*(1.f-.8f*std::abs(d.wingRoll.At(b.rollSpan)));
            }
            for(size_t j=0;j<b.vertices.size();++j){
                const auto& v=b.vertices[j];
                const auto* tie=b.ties.empty()||b.ties[j].first<0?nullptr:&b.ties[j];
                auto at=tie?rig.SkinPanel(*tie,skin):Vector3Transform(v.p,matrix);
                Vector3 normal=Vector3Normalize(transformDirection(v.n,normalMatrix));
                if(v.flex>0){
                    Vector3 axis=tie?tie->normal:v.n;
                    if(tie){
                        auto n=Vector3Lerp(transformDirection(axis,skin[tie->first]),transformDirection(axis,skin[tie->second]),tie->weight);
                        if(tie->rimWeight>0)n=Vector3Lerp(n,transformDirection(axis,skin[tie->rim]),tie->rimWeight);
                        normal=Vector3Normalize(n);
                    }
                    float dominant=std::abs(axis.y)>.45f?axis.y:std::abs(axis.z)>.45f?axis.z:axis.x;
                    at=Vector3Add(at,Vector3Scale(normal,(dominant<0?-1.f:1.f)*v.flex*bend*(dead?d.Size():1.f)));
                }
                if(b.fin.tip>=0){
                    float weight=b.fin.weights[j];
                    at=Vector3Lerp(at,Vector3Transform(at,finBend),weight);
                    Vector3 turned=transformDirection(normal,finBend);
                    normal=Vector3Normalize(Vector3Lerp(normal,turned,weight));
                }
                if(planted>0&&b.drive==JointDrive::Fin){
                    auto p=Vector3Transform(at,body);
                    int x=int(std::floor(p.x)),y=int(std::floor(p.y-.014f)),z=int(std::floor(p.z));
                    auto block=world->BodyMaterial(x,y,z);
                    if(IsSolid(block)){
                        float depth=y+BlockSurface(block,p.x-x,p.z-z)+.014f-p.y;
                        if(depth>0)at=Vector3Add(at,Vector3Scale(localUp,depth));
                    }
                }
                std::memcpy(mesh.vertices+3*index,&at,sizeof(at));
                std::memcpy(mesh.normals+3*index,&normal,sizeof(normal));++index;
                if((b.membrane||(planted>0&&b.drive==JointDrive::Fin))&&index%3==0){
                    Vector3 tri[3];std::memcpy(tri,mesh.vertices+3*(index-3),sizeof(tri));
                    auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(tri[1],tri[0]),Vector3Subtract(tri[2],tri[0])));
                    if(Vector3DotProduct(n,normal)<0)n=Vector3Negate(n);
                    for(int corner=index-3;corner<index;++corner)std::memcpy(mesh.normals+corner*3,&n,sizeof(n));
                }
            }
        }
        inst.poseAge=d.age;
        if(!dead){
            inst.bounds=GetMeshBoundingBox(mesh);
            float needed=DragonGroundClearance(*world,mesh,inst.bounds,body,rig.bodySurfaces);
            inst.groundLift=reset?needed:std::max(needed,inst.groundLift-std::max(0.f,dt)*4.f);
            if(inst.groundLift>.0001f){
                auto rotation=body;rotation.m12=rotation.m13=rotation.m14=0;
                auto delta=Vector3Transform({0,inst.groundLift,0},MatrixInvert(rotation));
                for(int j=0;j<mesh.vertexCount;++j){
                    mesh.vertices[3*j]+=delta.x;mesh.vertices[3*j+1]+=delta.y;mesh.vertices[3*j+2]+=delta.z;
                }
                for(auto& m:inst.lastPose){m.m12+=delta.x;m.m13+=delta.y;m.m14+=delta.z;}
                inst.bounds.min=Vector3Add(inst.bounds.min,delta);inst.bounds.max=Vector3Add(inst.bounds.max,delta);
            }
        }
        if(!dead&&(d.travel!=DragonTravel::Ground||!inst.trail.empty())){
            float airspeed=Vector3Length({d.vx-wind[0],d.vy-wind[1],d.vz-wind[2]});
            inst.TraceWings(rig,d,body,airspeed,d.Speeds(world->recipe.seed).flight,reset);
        }
        if(!mesh.vaoId)UploadMesh(&mesh,true);
        else{
            UpdateMeshBuffer(mesh,0,mesh.vertices,mesh.vertexCount*sizeof(Vector3),0);
            UpdateMeshBuffer(mesh,2,mesh.normals,mesh.vertexCount*sizeof(Vector3),0);
        }
        inst.phase=sampleTime;inst.flex=d.flex;inst.motion=d.motion;
    }
    return inst;
}
void DragonRenderer::DrawBody(const Dragon& d,Material terrain,const GoblinPose* dead,float age,const VoxelWorld* world){
    auto& mesh=PrepareBody(d,dead,age,world).mesh;
    auto& rig=rigs_[d.breed];
    if(!material_.maps)material_=LoadMaterialDefault();
    int coat=d.coat%int(rig.coats.size()+1);
    if(!rig.skins.contains(coat))rig.skins[coat]=LoadTexture((directory/rig.coats.at(coat-1)).string().c_str());
    material_.shader=terrain.shader;material_.maps[MATERIAL_MAP_DIFFUSE].texture=rig.skins.at(coat);
    flag(terrain.shader,"tileAtlas",0);flag(terrain.shader,"worldSurface",0);flag(terrain.shader,"playerCutout",1);
    int roughnessLocation=GetShaderLocation(terrain.shader,"actorRoughness");
    if(roughnessLocation>=0){float matte=1.f;SetShaderValue(terrain.shader,roughnessLocation,&matte,SHADER_UNIFORM_FLOAT);}
    // The wave advances while charging. After release all lit scales fade together.
    float charge=dead?0.f:(d.chargeTime>0?d.CrestCharge():-d.CrestCharge());
    int chargeLocation=charge!=0?GetShaderLocation(terrain.shader,"dorsalCharge"):-1;
    if(chargeLocation>=0)SetShaderValue(terrain.shader,chargeLocation,&charge,SHADER_UNIFORM_FLOAT);
    DrawMesh(mesh,material_,dead?MatrixTranslate(d.x,d.y,d.z):DragonTransform(d));
    if(roughnessLocation>=0){float off=0;SetShaderValue(terrain.shader,roughnessLocation,&off,SHADER_UNIFORM_FLOAT);}
    if(chargeLocation>=0){float off=0;SetShaderValue(terrain.shader,chargeLocation,&off,SHADER_UNIFORM_FLOAT);}
    flag(terrain.shader,"playerCutout",0);flag(terrain.shader,"tileAtlas",1);flag(terrain.shader,"worldSurface",1);
}
void DragonRenderer::DrawNest(const DragonNest& nest,Material terrain){
    auto& egg=eggs_[nest.kind];
    if(!egg.mesh.vaoId){
        std::filesystem::path path=HatchTexture(nest.kind);
        egg.mesh=LoadCreatureMesh(directory/(path.filename().string()+".mesh"));
        egg.texture=LoadTexture((directory/"textures/egg"/(path.string()+".png")).string().c_str());
    }
    if(!material_.maps)material_=LoadMaterialDefault();
    material_.shader=terrain.shader;material_.maps[MATERIAL_MAP_DIFFUSE].texture=egg.texture;
    flag(terrain.shader,"tileAtlas",0);flag(terrain.shader,"worldSurface",0);flag(terrain.shader,"playerCutout",1);
    DrawMesh(egg.mesh,material_,MatrixTranslate(nest.x+.5f,float(nest.y),nest.z+.5f));
    flag(terrain.shader,"playerCutout",0);flag(terrain.shader,"tileAtlas",1);flag(terrain.shader,"worldSurface",1);
}
void DragonRenderer::Collect(const std::vector<Dragon>& live,float x,float z){
    if(instances_.empty())return;
    std::unordered_set<uint32_t> nearby;
    for(const auto& d:live)if(std::abs(d.x-x)<145&&std::abs(d.z-z)<145)nearby.insert(d.id);
    std::erase_if(instances_,[&](auto& entry){
        if(nearby.contains(entry.first)||corpses_.contains(entry.first))return false;
        if(entry.second.mesh.vaoId)UnloadMesh(entry.second.mesh);
        return true;
    });
}
void DragonRenderer::ResetInstances(){bodyProbe_={};corpses_.clear();Collect({});}
Texture2D DragonRenderer::Portrait(int slot,const Dragon& dragon,bool headOnly,double time){
    auto& view=previews_.at(slot);
    if(view.id==dragon.id&&view.breed==dragon.breed&&view.head==headOnly&&time<view.next&&time>view.next-.2)return view.image.texture;
    auto& rig=rigs_[dragon.breed];if(rig.bones.empty())rig.Load(dragon.breed);
    auto visible=[&](int joint){
        if(!headOnly)return true;
        while(joint>=0){
            if(joint==rig.head||joint==rig.otherHead||rig.bones[joint].name=="lefthead")return true;
            joint=rig.bones[joint].parent;
        }
        return false;
    };
    auto& mesh=view.mesh;
    if(view.breed!=dragon.breed||view.head!=headOnly||!mesh.vaoId){
        if(mesh.vaoId)UnloadMesh(mesh);
        mesh={};
        for(int i=0;i<int(rig.bones.size());++i)if(visible(i))mesh.vertexCount+=int(rig.bones[i].vertices.size());
        if(!mesh.vertexCount)return {};
        mesh.triangleCount=mesh.vertexCount/3;
        mesh.vertices=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector3)));
        mesh.normals=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector3)));
        mesh.texcoords=static_cast<float*>(MemAlloc(mesh.vertexCount*sizeof(Vector2)));
        int k=0;for(int i=0;i<int(rig.bones.size());++i)if(visible(i))for(auto& v:rig.bones[i].vertices)
            std::memcpy(mesh.texcoords+2*k++,&v.uv,sizeof(v.uv));
    }
    view.id=dragon.id;view.breed=dragon.breed;view.head=headOnly;view.next=time+1./16;
    Dragon d=dragon;float t=float(std::fmod(time,10000.0))+d.id*.31f;
    if(!headOnly){
        d.weights.fill(0);d.motion=d.order==DragonOrder::Sleep?DragonMotion::Sleep:d.order==DragonOrder::Sit?DragonMotion::Sit:DragonMotion::Idle;
        d.weights[size_t(d.motion)]=1.f;d.bank=d.pitch=0;d.wingRoll={};d.finSpread={};d.diveTuck={};d.flare={};d.brakePosture=0;d.gesture=DragonGesture::None;d.phase=t;
        d.gaze.lookYaw.angle=.25f*std::sin(t*.9f);d.gaze.lookPitch.angle=.08f*std::cos(t*.8f);
    }
    auto pose=rig.Skeleton(d),skin=rig.SkinTransforms(pose);
    Vector3 direction=Vector3Normalize(headOnly?Vector3{.45f,.23f,-1.f}:Vector3{.68f,.38f,-1.f});
    Vector3 right=Vector3Normalize(Vector3CrossProduct({0,1,0},direction)),up=Vector3CrossProduct(direction,right);
    Vector3 low{1e8f,1e8f,1e8f},high=Vector3Negate(low);int k=0;
    for(int i=0;i<int(rig.bones.size());++i)if(visible(i)){
        const auto& b=rig.bones[i];
        const auto normalMatrix=b.drive==JointDrive::Fin?MatrixTranspose(MatrixInvert(pose[i])):pose[i];
        for(size_t j=0;j<b.vertices.size();++j,++k){
            auto& v=b.vertices[j];
            auto point=!b.ties.empty()&&b.ties[j].first>=0?Rig::SkinPanel(b.ties[j],skin):Vector3Transform(v.p,pose[i]);
            auto normal=Vector3Normalize(transformDirection(v.n,normalMatrix));
            std::memcpy(mesh.vertices+3*k,&point,sizeof(point));std::memcpy(mesh.normals+3*k,&normal,sizeof(normal));
            Vector3 projected{Vector3DotProduct(point,right),Vector3DotProduct(point,up),Vector3DotProduct(point,direction)};
            low=Vector3Min(low,projected);high=Vector3Max(high,projected);
        }
    }
    if(!mesh.vaoId)UploadMesh(&mesh,true);
    else{UpdateMeshBuffer(mesh,0,mesh.vertices,mesh.vertexCount*sizeof(Vector3),0);UpdateMeshBuffer(mesh,2,mesh.normals,mesh.vertexCount*sizeof(Vector3),0);}
    if(!view.image.id)view.image=LoadRenderTexture(headOnly?160:264,headOnly?160:144);
    auto mid=Vector3Scale(Vector3Add(low,high),.5f);
    auto center=Vector3Add(Vector3Add(Vector3Scale(right,mid.x),Vector3Scale(up,mid.y)),Vector3Scale(direction,mid.z));
    float aspect=float(view.image.texture.width)/view.image.texture.height;
    Camera3D camera{Vector3Add(center,Vector3Scale(direction,32.f)),center,{0,1,0},std::max(high.y-low.y,(high.x-low.x)/aspect)*1.12f,CAMERA_ORTHOGRAPHIC};
    if(!portraitShader_.id)portraitShader_=LoadShader("shaders/catalog.vert","shaders/catalog.frag");
    if(!material_.maps)material_=LoadMaterialDefault();
    int coat=d.coat%int(rig.coats.size()+1);
    if(!rig.skins.contains(coat))rig.skins[coat]=LoadTexture((directory/rig.coats.at(coat-1)).string().c_str());
    material_.maps[MATERIAL_MAP_DIFFUSE].texture=rig.skins.at(coat);
    Material mat=material_;mat.shader=portraitShader_;
    BeginTextureMode(view.image);ClearBackground(BLANK);BeginMode3D(camera);
    DrawMesh(mesh,mat,MatrixIdentity());EndMode3D();EndTextureMode();
    return view.image.texture;
}
void DragonRenderer::Clear(){
    for(auto& p:previews_){if(p.mesh.vaoId)UnloadMesh(p.mesh);if(p.image.id)UnloadRenderTexture(p.image);p={};}
    if(portraitShader_.id)UnloadShader(portraitShader_);portraitShader_={};
    ResetInstances();
    for(auto& [_,rig]:rigs_)for(auto& [coat,texture]:rig.skins)if(texture.id)UnloadTexture(texture);
    rigs_.clear();
    for(auto& [kind,egg]:eggs_){UnloadMesh(egg.mesh);UnloadTexture(egg.texture);}eggs_.clear();
    if(material_.maps)MemFree(material_.maps);
    material_={};
}
}

