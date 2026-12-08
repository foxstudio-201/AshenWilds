#include "GraphicsCommands.h"
#include "glad.h"
#include <vector>
namespace gfx {
bool SupportsDepthRegionClear(){return true;}
void ClearDepthRegion(int x,int y,int width,int height){
    glEnable(GL_SCISSOR_TEST);
    glScissor(x,y,width,height);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}
Fence* InsertFence(){return reinterpret_cast<Fence*>(glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0));}
bool Ready(Fence* fence){return glClientWaitSync(reinterpret_cast<GLsync>(fence),0,0)!=GL_TIMEOUT_EXPIRED;}
void Release(Fence* fence){glDeleteSync(reinterpret_cast<GLsync>(fence));}
void Ranges(std::span<const int> starts,std::span<const int> counts,bool indexed,bool){
    if(!indexed){glMultiDrawArrays(GL_TRIANGLES,starts.data(),counts.data(),GLsizei(counts.size()));return;}
    thread_local std::vector<const void*> offsets;
    offsets.clear();
    for(int first:starts)offsets.push_back(reinterpret_cast<const void*>(size_t(first)*sizeof(unsigned short)));
    glMultiDrawElements(GL_TRIANGLES,counts.data(),GL_UNSIGNED_SHORT,offsets.data(),GLsizei(counts.size()));
}
void DrawInstancedFoliage(unsigned,int,bool,const float*,int,bool){}
void CopyPositions(unsigned from,unsigned to,int bytes){
    glBindBuffer(GL_COPY_READ_BUFFER,from);glBindBuffer(GL_COPY_WRITE_BUFFER,to);
    glCopyBufferSubData(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,0,0,bytes);
    glBindBuffer(GL_COPY_READ_BUFFER,0);glBindBuffer(GL_COPY_WRITE_BUFFER,0);
}
unsigned Volume(int dim,const unsigned char* data){
    unsigned id=0;glGenTextures(1,&id);UseVolume(id);
    glTexImage3D(GL_TEXTURE_3D,0,GL_R8,dim,dim,dim,0,GL_RED,GL_UNSIGNED_BYTE,data);
    for(auto axis:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,GL_TEXTURE_WRAP_R})glTexParameteri(GL_TEXTURE_3D,axis,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    UseVolume(0);return id;
}
void UseVolume(unsigned id){glBindTexture(GL_TEXTURE_3D,id);}
void RemoveVolume(unsigned id){glDeleteTextures(1,&id);}
void MipLimit(unsigned id,int last){glBindTexture(GL_TEXTURE_2D,id);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,last);glBindTexture(GL_TEXTURE_2D,0);}
}
