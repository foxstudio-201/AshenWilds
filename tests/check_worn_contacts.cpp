#include "render/Wardrobe.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>

extern "C" void (*glfwGetProcAddress(const char*))();
struct ContactAudit {
    using ReadBuffer=void (*)(unsigned,std::ptrdiff_t,std::ptrdiff_t,void*);
    ReadBuffer read=reinterpret_cast<ReadBuffer>(glfwGetProcAddress("glGetBufferSubData"));
    float hair=0,cloth=0;const char* clip="";
    static Matrix joint(Transform t) {
        return MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),QuaternionToMatrix(t.rotation)),
                              MatrixTranslate(t.translation.x,t.translation.y,t.translation.z));
    }
    // Check submitted triangles against the interior of the block body. The
    // collision shells also include the outfit and a margin for the cloth faces.
    static float depth(Vector3 p,const BodyBox& b) {
        auto d=Vector3Subtract(Vector3Transform(p,b.inverse),b.center);
        return std::min({b.extent.x-std::abs(d.x),b.extent.y-std::abs(d.y),b.extent.z-std::abs(d.z)});
    }
    void sample(Wardrobe& w,float yaw) {
        const auto turn=MatrixRotateY(yaw*DEG2RAD);
        for(const auto& piece:w.pieces_) if(piece.part==Part::Hair && piece.style==w.look_[Part::Hair].style) {
            auto& mesh=w.model_.meshes[piece.mesh];
            std::vector<Vector3> vertices(mesh.vertexCount);
            rlEnableVertexBuffer(mesh.vboId[0]);read(0x8892,0,mesh.vertexCount*sizeof(Vector3),vertices.data());rlDisableVertexBuffer();
            auto frame=MatrixMultiply(w.skin_[piece.bone],turn);
            for(auto p:vertices) {
                auto point=Vector3Transform(p,frame);
                for(const auto& b:w.body_) if(b.upper && depth(point,b)>hair) {
                    hair=depth(point,b);if(hair>.009f) std::printf("HIT hair %s style %d mesh %d box %td depth %.4f\n",clip,piece.style,piece.mesh,&b-w.body_.data(),hair);
                }
            }
        }
        auto& c=w.cloak_;
        for(int i=0;i<c.mesh_.triangleCount;++i) {
            auto t=c.mesh_.indices+3*i;
            auto a=c.points_[t[0]],b=c.points_[t[1]],d=c.points_[t[2]];
            for(auto point:{a,b,d,Vector3Scale(Vector3Add(Vector3Add(a,b),d),1.f/3)})
                for(const auto& body:w.body_) if(depth(point,body)>cloth) {
                    cloth=depth(point,body);if(cloth>.012f) std::printf("HIT cape %s tri %d box %td depth %.4f\n",clip,i,&body-w.body_.data(),cloth);
                }
        }
    }
};
bool CheckWornContacts(Model& model) {
    ContactAudit audit;if(!audit.read) return false;
    int count=0;auto clips=LoadModelAnimations("assets/models/player.glb",&count);
    Wardrobe w;w.Bind(model);
    std::vector<Matrix> inverse(model.boneCount),skin(model.boneCount);
    for(int i=0;i<model.boneCount;++i) inverse[i]=MatrixInvert(ContactAudit::joint(model.bindPose[i]));
    int frames=0;
    for(int c=0;c<count;++c) {
        const auto& clip=clips[c];audit.clip=clip.name;Appearance look;
        look[Part::Hair].style=1+c%10;look[Part::Cape].style=1+c%3;
        look[Part::Shirt].style=3;w.Apply(model,look);
        for(int f=0;f<clip.frameCount;++f) {
            for(int i=0;i<model.boneCount;++i) skin[i]=MatrixMultiply(inverse[i],ContactAudit::joint(clip.framePoses[f][i]));
            float yaw=70*std::sin(frames*.08f);w.Update(skin,1.f/60,frames/60.f,clip.name,0,yaw);
            if(f%4==0 || f+1==clip.frameCount) audit.sample(w,yaw);
            ++frames;
        }
    }
    w.Release();UnloadModelAnimations(clips,count);
    std::printf("CONTACTS: %d clips, %d frames. Deepest sample inside expanded shell: hair %.2f mm, cape %.2f mm\n",
                count,frames,audit.hair*1000,audit.cloth*1000);
    return count>0 && audit.hair<.009f && audit.cloth<.012f;
}
