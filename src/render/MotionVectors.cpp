#include "render/MotionVectors.h"
#include "raymath.h"
#include "rlgl.h"
#include "glad.h"

void MotionVectors::Initialize(){shader_=LoadShader("shaders/actor_motion.vs","shaders/actor_motion.fs");}
void MotionVectors::Draw(const MovingMeshes& actors,unsigned motion,unsigned depth,int w,int h,
                         Matrix current,Matrix previous,Vector2 jitterDelta,bool reset){
    ++frame_;if(actors.empty())return;
    if(!framebuffer_)framebuffer_=rlLoadFramebuffer();
    rlFramebufferAttach(framebuffer_,motion,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
    RenderTexture2D target{};target.id=framebuffer_;target.texture.width=w;target.texture.height=h;
    BeginTextureMode(target);rlActiveDrawBuffers(1);rlDisableColorBlend();rlDisableBackfaceCulling();
    rlEnableShader(shader_.id);rlActiveTextureSlot(0);rlEnableTexture(depth);
    const int bias=GetShaderLocation(shader_,"jitterDelta"),pv=GetShaderLocation(shader_,"previousMVP"),cv=GetShaderLocation(shader_,"currentMVP");
    rlSetUniform(bias,&jitterDelta,RL_SHADER_UNIFORM_VEC2,1);
    for(auto& actor:actors){
        auto& mesh=*actor.mesh;if(!mesh.vaoId||!mesh.vboId||!mesh.vboId[0])continue;
        auto& entry=history_[mesh.vaoId];int bytes=mesh.vertexCount*3*sizeof(float);
        if(entry.vertices!=mesh.vertexCount){
            if(entry.positions)rlUnloadVertexBuffer(entry.positions);
            entry.positions=rlLoadVertexBuffer(nullptr,bytes,true);entry.vertices=mesh.vertexCount;entry.frame=0;
        }
        if(!reset&&entry.frame!=0&&entry.frame+1==frame_){
            rlSetUniformMatrix(cv,MatrixMultiply(actor.world,current));
            rlSetUniformMatrix(pv,MatrixMultiply(entry.world,previous));
            rlEnableVertexArray(mesh.vaoId);rlEnableVertexBuffer(entry.positions);
            rlSetVertexAttribute(8,3,RL_FLOAT,false,0,0);rlEnableVertexAttribute(8);
            if(mesh.indices)rlDrawVertexArrayElements(0,mesh.triangleCount*3,nullptr);
            else rlDrawVertexArray(0,mesh.vertexCount);
            rlDisableVertexAttribute(8);rlDisableVertexArray();rlDisableVertexBuffer();
        }
        // Capture the exact deformed buffer used by this draw, including skin, hair and cloth.
        glBindBuffer(GL_COPY_READ_BUFFER,mesh.vboId[0]);glBindBuffer(GL_COPY_WRITE_BUFFER,entry.positions);
        glCopyBufferSubData(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,0,bytes);
        entry.world=actor.world;entry.frame=frame_;
    }
    glBindBuffer(GL_COPY_READ_BUFFER,0);glBindBuffer(GL_COPY_WRITE_BUFFER,0);
    rlDisableTexture();rlDisableShader();rlEnableBackfaceCulling();rlEnableColorBlend();EndTextureMode();
}
void MotionVectors::Release(){
    for(const auto& entry:history_)rlUnloadVertexBuffer(entry.second.positions);history_.clear();
    if(framebuffer_)rlUnloadFramebuffer(framebuffer_);framebuffer_=0;UnloadShader(shader_);
}
