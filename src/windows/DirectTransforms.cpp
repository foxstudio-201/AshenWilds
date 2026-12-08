#include "DirectRL.h"
#include <algorithm>
using namespace ashen::dx;

void rlMatrixMode(int mode) {
    auto& r=R(); r.mode=mode;
    r.current=mode==RL_PROJECTION?&r.projection:&r.view;
}
void rlPushMatrix(){
    auto& r=R();
    if(r.mode==RL_MODELVIEW)r.current=&r.transform;
    r.stack.push_back(*r.current);
}
void rlPopMatrix(){
    auto& r=R();
    if(r.stack.empty())return;
    *r.current=r.stack.back();r.stack.pop_back();
    if(r.stack.empty()&&r.mode==RL_MODELVIEW)r.current=&r.view;
}
void rlLoadIdentity(){*R().current=MatrixIdentity();}
void rlTranslatef(float x,float y,float z){*R().current=MatrixMultiply(MatrixTranslate(x,y,z),*R().current);}
void rlScalef(float x,float y,float z){*R().current=MatrixMultiply(MatrixScale(x,y,z),*R().current);}
void rlRotatef(float angle,float x,float y,float z){*R().current=MatrixMultiply(MatrixRotate({x,y,z},angle*DEG2RAD),*R().current);}
void rlMultMatrixf(const float* m){
    Matrix t{m[0],m[4],m[8],m[12],m[1],m[5],m[9],m[13],m[2],m[6],m[10],m[14],m[3],m[7],m[11],m[15]};
    *R().current=MatrixMultiply(t,*R().current);
}
void rlFrustum(double l,double r,double b,double t,double n,double f){*R().current=MatrixMultiply(*R().current,MatrixFrustum(l,r,b,t,n,f));}
void rlOrtho(double l,double r,double b,double t,double n,double f){*R().current=MatrixMultiply(*R().current,MatrixOrtho(l,r,b,t,n,f));}
Matrix rlGetMatrixProjection(){return R().projection;}
Matrix rlGetMatrixModelview(){return R().view;}
Matrix rlGetMatrixTransform(){return R().transform;}
void rlSetMatrixProjection(Matrix p){R().projection=p;}
void rlSetMatrixModelview(Matrix v){R().view=v;}
void rlSetClipPlanes(double n,double f){R().nearClip=n;R().farClip=f;}
double rlGetCullDistanceNear(){return R().nearClip;}
double rlGetCullDistanceFar(){return R().farClip;}
void rlViewport(int x,int y,int w,int h){
    auto& dev=R().device;
    D3D11_VIEWPORT view{float(x),float(R().frame.boundTarget?y:int(dev.Height())-y-h),float(w),float(h),0,1};
    if(view.TopLeftX==dev.lastViewport.TopLeftX&&view.TopLeftY==dev.lastViewport.TopLeftY&&
       view.Width==dev.lastViewport.Width&&view.Height==dev.lastViewport.Height&&
       view.MinDepth==dev.lastViewport.MinDepth&&view.MaxDepth==dev.lastViewport.MaxDepth)return;
    dev.lastViewport=view;
    dev.context->RSSetViewports(1,&view);
}
void rlSetFramebufferWidth(int w){R().width=w;}
void rlSetFramebufferHeight(int h){R().height=h;}
int rlGetFramebufferWidth(){return R().width;}
int rlGetFramebufferHeight(){return R().height;}
void rlEnableColorBlend(){R().state.blend=true;}
void rlDisableColorBlend(){R().state.blend=false;}
void rlSetBlendMode(int mode){if(mode!=R().state.blendMode){R().Flush();R().state.blendMode=mode;}}
void rlEnableDepthTest(){R().state.depth=true;}
void rlDisableDepthTest(){R().state.depth=false;}
void rlEnableDepthMask(){R().state.depthWrite=true;}
void rlDisableDepthMask(){R().state.depthWrite=false;}
void rlEnableBackfaceCulling(){R().state.cull=true;}
void rlDisableBackfaceCulling(){R().state.cull=false;}
void rlSetCullFace(int mode){R().state.front=mode==RL_CULL_FACE_FRONT;}
void rlColorMask(bool r,bool g,bool b,bool a){R().state.mask=(r?1:0)|(g?2:0)|(b?4:0)|(a?8:0);}
void rlEnableWireMode(){R().state.wire=true;}
void rlDisableWireMode(){R().state.wire=false;R().points=false;}
void rlEnablePointMode(){R().points=true;}
void rlEnableScissorTest(){R().state.scissor=true;}
void rlDisableScissorTest(){R().state.scissor=false;}
void rlScissor(int x,int y,int w,int h){
    auto& dev=R().device;
    int top=R().frame.boundTarget?y:int(dev.Height())-y-h;
    D3D11_RECT rect{x,top,x+w,top+h};
    if(rect.left==dev.lastScissor.left&&rect.top==dev.lastScissor.top&&
       rect.right==dev.lastScissor.right&&rect.bottom==dev.lastScissor.bottom)return;
    dev.lastScissor=rect;
    dev.context->RSSetScissorRects(1,&rect);
}
void rlClearColor(unsigned char r,unsigned char g,unsigned char b,unsigned char a){
    auto& v=R().rgba;v[0]=r/255.f;v[1]=g/255.f;v[2]=b/255.f;v[3]=a/255.f;
}
void rlClearScreenBuffers(){R().frame.Clear(R().rgba);}
int rlGetVersion(){return 1200;}
bool rlIsStereoRenderEnabled(){return R().stereo;}
void rlEnableStereoRender(){R().stereo=true;}
void rlDisableStereoRender(){R().stereo=false;}
Matrix rlGetMatrixProjectionStereo(int eye){return R().eyeProjection.at(eye);}
Matrix rlGetMatrixViewOffsetStereo(int eye){return R().eyeOffset.at(eye);}
void rlSetMatrixProjectionStereo(Matrix r,Matrix l){R().eyeProjection={r,l};}
void rlSetMatrixViewOffsetStereo(Matrix r,Matrix l){R().eyeOffset={r,l};}
