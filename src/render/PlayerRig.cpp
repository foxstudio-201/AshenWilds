#include "render/PlayerRig.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
Matrix JointMatrix(const Transform& t) {
    return MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),QuaternionToMatrix(t.rotation)),
                          MatrixTranslate(t.translation.x,t.translation.y,t.translation.z));
}
float SmoothStep(float low,float high,float v) {
    const float t=std::clamp((v-low)/(high-low),0.f,1.f);
    return t*t*(3.f-2.f*t);
}
float BlinkAt(float phase) {
    if(phase<0 || phase>.235f) return 0;
    if(phase<.075f) return SmoothStep(0.f,.075f,phase);
    return 1.f-SmoothStep(.105f,.235f,phase);
}
}

void PlayerRig::Bind(Model& m) {
    auto joint=[&](const std::string& name) {
        for(int i=0;i<m.boneCount;++i) if(name==m.bones[i].name) return i;
        return -1;
    };
    branches_.resize(m.boneCount);
    skinMatrices_.resize(m.boneCount); normalMatrices_.resize(m.boneCount);
    for(int i=0;i<m.boneCount;++i) inverseBind_.push_back(MatrixInvert(JointMatrix(m.bindPose[i])));
    for(int i=0;i<m.boneCount;++i) {
        int b=i;
        for(int n=0;b>=0 && b<m.boneCount && n<m.boneCount;++n) {
            branches_[b].push_back(i);
            b=m.bones[b].parent;
        }
    }
    head_=joint("head"); jaw_=joint("jaw");
    chestWrap_=joint("chest_wrap");
    if(head_>=0) headBind_=m.bindPose[head_].rotation;
    for(int side=0;side<2;++side) {
        const std::string s=side ? ".R" : ".L";
        eyes_[side]=joint("eye"+s); lids_[side]=joint("lid"+s);
        breasts_[side].bone=joint("breast"+s);
        brows_[side]=joint("brow"+s); lips_[side]=joint("lip_corner"+s);
        limbs_[side]={joint("thigh"+s),joint("shin"+s),joint("foot"+s),{}};
        limbs_[side+2]={joint("upperarm"+s),joint("forearm"+s),joint("hand"+s),{}};
    }
    const int mouth=joint("mouth_inner");
    // Corners of each rigid skin part preserve the orientation of toes and fingers.
    std::vector<BoundingBox> bounds(m.boneCount,{{1e20f,1e20f,1e20f},{-1e20f,-1e20f,-1e20f}});
    for(int mi=0;mi<m.meshCount;++mi) {
        const Mesh& mesh=m.meshes[mi];
        const auto atlas=m.materials[m.meshMaterial[mi]].maps[MATERIAL_MAP_ALBEDO].texture;
        if(!mesh.boneIds || !mesh.boneWeights || !mesh.vertices) continue;
        for(int v=0;v<mesh.vertexCount;++v) {
            const float* weights=mesh.boneWeights+v*4;
            int b=mesh.boneIds[v*4+(std::max_element(weights,weights+4)-weights)];
            if(b>=m.boneCount) continue;
            Vector3 p{mesh.vertices[3*v],mesh.vertices[3*v+1],mesh.vertices[3*v+2]};
            if((b==lids_[0]||b==lids_[1]) && mesh.texcoords2 && atlas.width!=256){
                pixelLids_.push_back({mesh.vertices+3*v+1,p.y,mesh.texcoords2[2*v]});
            }else if(atlas.width==256 && atlas.height==256 && mesh.texcoords2){
                for(int k=0;k<2;++k){
                    float offset=mesh.texcoords2[2*v+k];
                    if(std::abs(offset)>1e-7f)pixelLids_.push_back({mesh.vertices+3*v+k+1,mesh.vertices[3*v+k+1],offset});
                }
            }else if(b==lids_[0] || b==lids_[1]) {
                if(atlas.width==256 && atlas.height==256)
                    pixelLids_.push_back({mesh.vertices+3*v+1,p.y,(p.y-1.6744f)*11.5f});
                else lidVertices_.push_back({mesh.vertices+3*v+2,m.bindPose[b].translation.z,p.z-m.bindPose[b].translation.z});
            }
            if(b==mouth)
                mouthVertices_.push_back({mesh.vertices+3*v+1,p.y,p.y-m.bindPose[b].translation.y});
            bounds[b].min=Vector3Min(bounds[b].min,p); bounds[b].max=Vector3Max(bounds[b].max,p);
        }
    }
    auto corners=[&](int b,std::vector<Probe>& out) {
        const auto box=bounds[b];
        if(box.min.x>box.max.x) return;
        const auto bind=m.bindPose[b];
        for(int i=0;i<8;++i) {
            Vector3 p{i&1?box.max.x:box.min.x,i&2?box.max.y:box.min.y,i&4?box.max.z:box.min.z};
            out.push_back({b,Vector3Divide(Vector3RotateByQuaternion(Vector3Subtract(p,bind.translation),
                                      QuaternionInvert(bind.rotation)),bind.scale)});
        }
    };
    for(auto& limb:limbs_)if(limb.end>=0){
        BoundingBox box{{1e20f,1e20f,1e20f},{-1e20f,-1e20f,-1e20f}};
        for(int b:branches_[limb.end]){
            corners(b,limb.sole);
            box.min=Vector3Min(box.min,bounds[b].min);box.max=Vector3Max(box.max,bounds[b].max);
        }
        if(!limb.sole.empty())limb.size={box.max.x-box.min.x,box.max.z-box.min.z};
    }
    if(head_>=0) corners(head_,headHull_);
    eyeSocket_.reset();
    if(head_>=0 && eyes_[0]>=0 && eyes_[1]>=0){
        auto eyeCenter=[&](int joint){
            const auto& box=bounds[joint];
            return box.min.x<=box.max.x?Vector3Lerp(box.min,box.max,.5f):m.bindPose[joint].translation;
        };
        const auto middle=Vector3Lerp(eyeCenter(eyes_[0]),eyeCenter(eyes_[1]),.5f);
        eyeSocket_=Probe{head_,Vector3Transform(middle,inverseBind_[head_])};
    }else if(head_>=0&&!headHull_.empty()){
        const auto& face=bounds[head_];
        Vector3 middle{(face.min.x+face.max.x)*.5f,std::lerp(face.min.y,face.max.y,.48f),face.max.z};
        eyeSocket_=Probe{head_,Vector3Transform(middle,inverseBind_[head_])};
    }
}
std::optional<Vector3> PlayerRig::EyePosition(const Pose& pose) const {
    if(!eyeSocket_ || eyeSocket_->bone>=int(pose.size()))return {};
    return Point(pose,*eyeSocket_);
}
Vector3 PlayerRig::Point(const Pose& pose,const Probe& p) {
    const auto& bone=pose[p.bone];
    return Vector3Add(bone.translation,Vector3RotateByQuaternion(Vector3Multiply(p.local,bone.scale),bone.rotation));
}
std::array<SoleContact,2> PlayerRig::Soles(const Pose& pose) const {
    std::array<SoleContact,2> result{};
    for(int side=0;side<2;++side){
        const auto& probes=limbs_[side].sole;if(probes.empty()||pose.empty()){result[side].point.y=99;continue;}
        float lowest=Point(pose,probes.front()).y;
        for(const auto& probe:probes)lowest=std::min(lowest,Point(pose,probe).y);
        Vector3 lo{1e10f,lowest,1e10f},hi{-1e10f,lowest,-1e10f};
        for(const auto& probe:probes){
            auto v=Point(pose,probe);
            if(v.y<=lowest+.035f){lo=Vector3Min(lo,v);hi=Vector3Max(hi,v);}
        }
        const auto& rotation=skinMatrices_[limbs_[side].end];
        result[side]={{(lo.x+hi.x)*.5f,lowest,(lo.z+hi.z)*.5f},std::atan2(rotation.m8,rotation.m10),limbs_[side].size};
    }return result;
}
Vector3 PlayerRig::HeadTop(const Pose& pose) const {
    if(headHull_.empty()) return Vector3Add(pose[head_].translation,{0,.4f,0});
    Vector3 top=Point(pose,headHull_[0]), center{};
    for(const auto& p:headHull_) {
        const auto v=Point(pose,p);
        top.y=std::max(top.y,v.y); center=Vector3Add(center,v);
    }
    center=Vector3Scale(center,1.f/static_cast<float>(headHull_.size()));
    center.y=top.y;
    return center;
}
void PlayerRig::Rotate(Pose& pose,int root,Quaternion change) const {
    if(root<0) return;
    const auto pivot=pose[root].translation;
    for(int i:branches_[root]) {
        pose[i].translation=Vector3Add(pivot,Vector3RotateByQuaternion(Vector3Subtract(pose[i].translation,pivot),change));
        pose[i].rotation=QuaternionMultiply(change,pose[i].rotation);
    }
}
void PlayerRig::Reach(Pose& pose,const Limb& l,Vector3 target,Vector3 pole,bool knee) const {
    const Vector3 a=pose[l.upper].translation,b=pose[l.middle].translation,c=pose[l.end].translation;
    if(Vector3DistanceSqr(c,target)<.0000001f) return;
    const float upper=Vector3Distance(a,b),lower=Vector3Distance(b,c);
    if(std::min(upper,lower)<.001f) return;
    Vector3 axis=Vector3Normalize(Vector3Subtract(target,a));
    if(Vector3LengthSqr(axis)<.5f) return;
    // Limit knee flexion to 158 degrees, preserving segment lengths at either limit.
    const float minimum=knee?std::sqrt(upper*upper+lower*lower+2.f*upper*lower*std::cos(158.f*DEG2RAD)):std::abs(upper-lower);
    const float d=std::clamp(Vector3Distance(target,a),minimum+.0001f,upper+lower-.0001f);
    target=Vector3Add(a,Vector3Scale(axis,d));
    auto project=[&](Vector3 v){return Vector3Subtract(v,Vector3Scale(axis,Vector3DotProduct(axis,v)));};
    // A nearly straight leg has no reliable bend plane. Both knees hinge toward model-forward (+Z).
    Vector3 bend=knee?project(pole):project(Vector3Subtract(b,a));
    if(knee&&Vector3LengthSqr(bend)<.000001f)bend=Vector3CrossProduct(axis,{1,0,0});
    if(Vector3LengthSqr(bend)<.000025f) bend=project(pole);
    if(Vector3LengthSqr(bend)<.000001f) bend=Vector3Perpendicular(axis);
    const float along=(upper*upper-lower*lower+d*d)/(2*d);
    const Vector3 wanted=Vector3Add(Vector3Add(a,Vector3Scale(axis,along)),
        Vector3Scale(Vector3Normalize(bend),std::sqrt(std::max(0.f,upper*upper-along*along))));
    const Quaternion original=pose[l.end].rotation;
    auto align=[](Vector3 from,Vector3 to){return QuaternionFromVector3ToVector3(Vector3Normalize(from),Vector3Normalize(to));};
    Rotate(pose,l.upper,align(Vector3Subtract(b,a),Vector3Subtract(wanted,a)));
    const auto elbow=pose[l.middle].translation;
    Rotate(pose,l.middle,align(Vector3Subtract(pose[l.end].translation,elbow),Vector3Subtract(target,elbow)));
    Rotate(pose,l.end,QuaternionMultiply(original,QuaternionInvert(pose[l.end].rotation)));
}
void PlayerRig::PlaceRightHand(Pose& pose,Vector3 wrist) const{
    const auto& arm=limbs_[3];
    if(arm.upper>=0&&arm.middle>=0&&arm.end>=0)Reach(pose,arm,wrist,{-.65f,0,-1.f});
}
void PlayerRig::GroundLegs(Pose& pose,float floor,float dt,const std::function<float(Vector3)>& surface){
    if(!surface){supportOffset_={};return;}
    auto soles=Soles(pose);
    float settle=1-std::exp(-20.f*std::clamp(dt,0.f,.15f));
    for(int i=0;i<2;++i){
        auto& l=limbs_[i];
        if(l.upper<0||l.middle<0||l.end<0||l.sole.empty()){supportOffset_[i]=0;continue;}
        auto mid=soles[i].point;
        float top=surface(mid);
        // Probe inside the footprint so an adjacent rock only lifts a foot that overlaps it.
        for(const auto& probe:l.sole){
            auto corner=Point(pose,probe);
            if(corner.y<mid.y+.045f)top=std::max(top,surface(Vector3Lerp(mid,corner,.78f)));
        }
        float goal=std::isfinite(top)?top-floor:0.f;
        supportOffset_[i]=std::lerp(supportOffset_[i],goal,settle);
    }
    float pelvis=std::min({0.f,supportOffset_[0],supportOffset_[1]});
    for(auto& bone:pose)bone.translation.y+=pelvis;
    for(int i=0;i<2;++i){
        const auto& limb=limbs_[i];
        if(limb.end<0||limb.middle<0||limb.upper<0||limb.sole.empty())continue;
        auto target=pose[limb.end].translation;
        // Retain the swing height authored in the walk and run clips.
        target.y+=supportOffset_[i]-pelvis+std::max(0.f,floor-soles[i].point.y);
        Reach(pose,limb,target,{0,0,1},true);
    }
}
void PlayerRig::Contacts(Pose& pose,const std::string& clip,const std::function<float(Vector3)>& surface) {
    if(clip.starts_with("Fly")||clip.starts_with("Swim")||clip=="TreadWater"||clip=="DiveDown"||clip=="Jump"||clip=="Fall"||clip=="Roll") return;
    for(int i=0;i<4;++i) {
        const auto& limb=limbs_[i];
        if(limb.upper<0 || limb.middle<0 || limb.end<0 || limb.sole.empty()) continue;
        const bool hand=i>=2;
        if(hand && clip!="Sit" && clip!="Crawl" && clip!="Prone") continue;
        Vector3 target=pose[limb.end].translation;
        float lowest=std::numeric_limits<float>::max();
        for(const auto& p:limb.sole) {
            const auto v=Point(pose,p);
            lowest=std::min(lowest,v.y-surface(v));
        }
        if(i==3 && clip=="Sit" && limbs_[1].middle>=0 && limbs_[1].upper>=0) {
            // Rest the right palm over the near thigh; the left supports the torso.
            target=Vector3Lerp(pose[limbs_[1].upper].translation,pose[limbs_[1].middle].translation,.70f);
            target.y+=.13f;
        } else {
            float capture=hand ? .24f : .065f;
            if(clip=="Sit" && hand) capture=.40f;
            if(clip=="CrouchWalk") capture=.018f; // The low swing foot must clear the terrace.
            if(lowest>capture) continue;
            float weight=1.f-SmoothStep(capture*.48f,capture,lowest);
            target.y+=std::clamp(.002f-lowest,-capture,.22f)*weight;
        }
        Reach(pose,limb,target,hand ? Vector3{i==2?.6f:-.6f,0,-1} : Vector3{0,0,1},!hand);
    }
}
void PlayerRig::Body(Pose& pose,bool female,const std::array<float,2>& sizes,float dt,float yaw) {
    if(chestWrap_>=0 && chestWrap_<int(pose.size()) && !female)
        pose[chestWrap_].scale=Vector3Scale(pose[chestWrap_].scale,.001f);
    for(size_t side=0;side<breasts_.size();++side) {
        auto& spring=breasts_[side];
        if(spring.bone<0 || spring.bone>=int(pose.size())) continue;
        auto& joint=pose[spring.bone];
        joint.scale=Vector3Scale(joint.scale,female?sizes[side]:.001f);
        if(!female) {spring.ready=false;continue;}
        const Quaternion turn=QuaternionFromAxisAngle({0,1,0},yaw);
        const Vector3 anchor=Vector3RotateByQuaternion(joint.translation,turn);
        if(!spring.ready || dt<=0 || dt>.12f || Vector3DistanceSqr(anchor,spring.tip)>.1f) {
            spring.tip=anchor;spring.velocity={};spring.ready=true;continue;
        }
        const int steps=std::max(1,int(std::ceil(dt*120)));
        const float step=dt/steps;
        for(int i=0;i<steps;++i) {
            Vector3 force=Vector3Subtract(Vector3Scale(Vector3Subtract(anchor,spring.tip),155.f),Vector3Scale(spring.velocity,20.f));
            spring.velocity=Vector3Add(spring.velocity,Vector3Scale(force,step));
            spring.tip=Vector3Add(spring.tip,Vector3Scale(spring.velocity,step));
        }
        auto lag=Vector3ClampValue(Vector3Subtract(spring.tip,anchor),0,.018f);
        spring.tip=Vector3Add(anchor,lag);
        joint.translation=Vector3Add(joint.translation,Vector3RotateByQuaternion(lag,QuaternionInvert(turn)));
    }
}
void PlayerRig::Face(Pose& pose,float time,float dt,Vector2 gaze) {
    if(head_<0) return;
    // Lid closure, brow lift, brow slope, lip lift and jaw drop in neutral head space.
    static constexpr float looks[][5]={{0,0,0,0,0},{.13f,.01f,-.11f,.023f,.005f},
        {.28f,-.022f,.25f,-.012f,0},{0,.037f,-.08f,-.003f,.036f},{.73f,-.008f,-.04f,-.006f,.004f}};
    float ease=1.f-std::exp(-14.f*dt);
    for(int i=0;i<5;++i) features_[i]=Lerp(features_[i],looks[std::clamp(expression_,0,4)][i],ease);
    manualBlink_+=dt;
    float phase=std::fmod(time,10.7f);
    float close=std::max({BlinkAt(phase-1.7f),BlinkAt(phase-5.4f),BlinkAt(phase-5.72f),BlinkAt(phase-8.4f),BlinkAt(manualBlink_)});
    close=Lerp(features_[0],1.f,close);
    float fixation=std::floor(time*1.17f);
    gaze.x=std::clamp(gaze.x+.025f*std::sin(fixation*2.79f),-1.f,1.f);
    gaze.y=std::clamp(gaze.y+.02f*std::cos(fixation*1.52f),-1.f,1.f);
    eyesAim_=Vector2Lerp(eyesAim_,gaze,1.f-std::exp(-26.f*dt));
    Quaternion head=QuaternionMultiply(pose[head_].rotation,QuaternionInvert(headBind_));
    auto shift=[&](int i,Vector3 v){if(i>=0)pose[i].translation=Vector3Add(pose[i].translation,Vector3RotateByQuaternion(v,head));};
    // Shorten each lid towards its hinge before rotating it down. Its leading
    // edge stays in front of the iris through every intermediate blink pose.
    for(auto v:lidVertices_) *v.coordinate=v.base+v.offset*std::max(.025f,close);
    for(auto v:pixelLids_) *v.coordinate=v.base+v.offset*close;
    for(auto v:mouthVertices_) *v.coordinate=v.base+v.offset*(features_[4]/.007f);
    for(int i=0;i<2;++i) {
        float side=i ? -1.f : 1.f;
        shift(eyes_[i],{eyesAim_.x*.034f,-eyesAim_.y*.019f,0});
        if(pixelLids_.empty()) Rotate(pose,lids_[i],QuaternionFromAxisAngle(Vector3RotateByQuaternion({1,0,0},head),-PI*.5f));
        shift(brows_[i],{0,features_[1],0});
        Rotate(pose,brows_[i],QuaternionFromAxisAngle(Vector3RotateByQuaternion({0,0,1},head),side*features_[2]));
        shift(lips_[i],{0,features_[3]*.35f-features_[4],0});
        Rotate(pose,lips_[i],QuaternionFromAxisAngle(Vector3RotateByQuaternion({0,0,1},head),side*features_[3]*25.f));
    }
    shift(jaw_,{0,-features_[4],0});
}

void PlayerRig::Skin(Model& model,const Pose& pose) {
    for(size_t b=0;b<pose.size();++b) {
        skinMatrices_[b]=MatrixMultiply(inverseBind_[b],JointMatrix(pose[b]));
        Matrix normal=MatrixTranspose(MatrixInvert(skinMatrices_[b]));
        normal.m12=normal.m13=normal.m14=0;
        normalMatrices_[b]=normal;
    }
    for(int m=0;m<model.meshCount;++m) {
        const auto& mesh=model.meshes[m];
        if(!mesh.animVertices || !mesh.boneIds || !mesh.boneWeights) continue;
        for(int i=0;i<mesh.vertexCount;++i) {
            int at=i*3;
            Vector3 p{mesh.vertices[at],mesh.vertices[at+1],mesh.vertices[at+2]},n{};
            if(mesh.normals) n={mesh.normals[at],mesh.normals[at+1],mesh.normals[at+2]};
            Vector3 point{},normal{};
            float total=0;
            for(int j=i*4;j<i*4+4;++j) {
                float weight=mesh.boneWeights[j];
                int joint=mesh.boneIds[j];
                if(weight<=0 || joint>=model.boneCount) continue;
                point=Vector3Add(point,Vector3Scale(Vector3Transform(p,skinMatrices_[joint]),weight));
                normal=Vector3Add(normal,Vector3Scale(Vector3Transform(n,normalMatrices_[joint]),weight));
                total+=weight;
            }
            if(total==0) {point=p;normal=n;}
            mesh.animVertices[at]=point.x; mesh.animVertices[at+1]=point.y; mesh.animVertices[at+2]=point.z;
            if(mesh.animNormals) {
                normal=Vector3Normalize(normal);
                mesh.animNormals[at]=normal.x; mesh.animNormals[at+1]=normal.y; mesh.animNormals[at+2]=normal.z;
            }
        }
        int bytes=mesh.vertexCount*3*sizeof(float);
        UpdateMeshBuffer(mesh,0,mesh.animVertices,bytes,0);
        if(mesh.animNormals) UpdateMeshBuffer(mesh,2,mesh.animNormals,bytes,0);
    }
}
