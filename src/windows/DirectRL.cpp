#include "DirectRL.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

extern "C" void* GetWindowHandle(void);
extern "C" int GetPixelDataSize(int, int, int);
using namespace ashen::dx;
namespace {
std::unique_ptr<Runtime> runtime;
bool sync = true;
constexpr size_t batchSize = 32768;
std::filesystem::path stagePath(const char* path, const char* extension) {
    auto name = path ? std::filesystem::path(path).stem().string() : "default";
    return std::filesystem::path("shaders/direct") / (name + extension);
}
}
namespace ashen::dx {
Runtime& R() { return *runtime; }

void Runtime::ApplyState() {
    state.flip = frame.boundTarget != 0;
    if (hasAppliedState && state == appliedState) return;
    appliedState = state;
    hasAppliedState = true;
    auto it = states.find(state);
    if (it == states.end()) {
        StateObjects native;
        D3D11_BLEND_DESC bd{};
        auto& b = bd.RenderTarget[0];
        b.BlendEnable = state.blend;
        b.RenderTargetWriteMask = state.mask;
        b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
        b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        switch (state.blendMode) {
            case RL_BLEND_ADDITIVE: b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_ONE; break;
            case RL_BLEND_MULTIPLIED: b.SrcBlend = D3D11_BLEND_DEST_COLOR; break;
            case RL_BLEND_ADD_COLORS: b.SrcBlend = b.DestBlend = D3D11_BLEND_ONE; break;
            case RL_BLEND_SUBTRACT_COLORS: b.SrcBlend = b.DestBlend = D3D11_BLEND_ONE; b.BlendOp = D3D11_BLEND_OP_SUBTRACT; break;
            case RL_BLEND_ALPHA_PREMULTIPLY: b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_ONE; break;
        }
        Check(device.raster->CreateBlendState(&bd,&native.blend),"Create blend state");
        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable = state.depth;
        dd.DepthWriteMask = state.depthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        Check(device.raster->CreateDepthStencilState(&dd,&native.depth),"Create depth state");
        D3D11_RASTERIZER_DESC rd{};
        rd.CullMode = state.cull ? (state.front ? D3D11_CULL_FRONT : D3D11_CULL_BACK) : D3D11_CULL_NONE;
        rd.FrontCounterClockwise = !state.flip;
        rd.DepthClipEnable = TRUE;
        rd.FillMode = state.wire ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
        rd.ScissorEnable = state.scissor;
        Check(device.raster->CreateRasterizerState(&rd,&native.raster),"Create raster state");
        it = states.emplace(state,std::move(native)).first;
    }
    auto& s = it->second;
    device.context->OMSetBlendState(s.blend.Get(), nullptr, ~0u);
    device.context->OMSetDepthStencilState(s.depth.Get(), 0);
    device.context->RSSetState(s.raster.Get());
}

void Runtime::Flush() {
    if (batch.empty()) return;
    expandedScratch.clear();
    if (expandedScratch.capacity() < batch.size() * 3 / 2) expandedScratch.reserve(batch.size() * 3 / 2);
    drawsScratch.clear();
    for (size_t i=0; i<runs.size(); ++i) {
        auto& run=runs[i];
        size_t end=i+1<runs.size()?runs[i+1].start:batch.size();
        unsigned first=unsigned(expandedScratch.size());
        if (run.mode == RL_QUADS) {
            for (size_t j=run.start;j+3<end;j+=4) for (int index : {0,1,2,0,2,3}) expandedScratch.push_back(batch[j+index]);
        } else expandedScratch.insert(expandedScratch.end(),batch.begin()+run.start,batch.begin()+end);
        drawsScratch.push_back({first,unsigned(expandedScratch.size())-first,run.texture,run.mode==RL_LINES?D3D11_PRIMITIVE_TOPOLOGY_LINELIST:D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST});
    }
    if (!expandedScratch.empty()) {
        UINT baseVertex = 0;
        frame.StreamAppend(stream,streamCapacity,streamCursor,expandedScratch.data(),UINT(expandedScratch.size()*sizeof(BatchVertex)),sizeof(BatchVertex),baseVertex);
        if (batchVertices.attributes[0].buffer != stream) {
            auto attr=[&](int index, UINT offset, DXGI_FORMAT fmt) {
                batchVertices.attributes[index]={stream,sizeof(BatchVertex),offset,0,fmt,true};
            };
            attr(0,offsetof(BatchVertex,pos),DXGI_FORMAT_R32G32B32_FLOAT);
            attr(1,offsetof(BatchVertex,uv),DXGI_FORMAT_R32G32_FLOAT);
            attr(2,offsetof(BatchVertex,normal),DXGI_FORMAT_R32G32B32_FLOAT);
            attr(3,offsetof(BatchVertex,color),DXGI_FORMAT_R8G8B8A8_UNORM);
            ++batchVertices.version;
        }
        unsigned oldShader=shader;
        shader=batchShader;
        rlSetUniformMatrix(frame.Location(shader,"mvp"),MatrixMultiply(view,projection));
        rlSetUniformMatrix(frame.Location(shader,"matProjection"),projection);
        const float diffuse[]{1,1,1,1};
        frame.Constant(shader,frame.Location(shader,"colDiffuse"),diffuse,sizeof(diffuse));
        int unit=0;
        frame.Constant(shader,frame.Location(shader,"texture0"),&unit,4);
        unsigned oldTexture=frame.units[0];
        ApplyState();
        for(auto& draw:drawsScratch) {
            frame.units[0]=draw.texture;
            if(draw.count)frame.Draw(shader,batchVertices,baseVertex+draw.start,draw.count,1,false,draw.topology);
        }
        frame.units[0]=oldTexture;
        shader=oldShader;
    }
    batch.clear();
    runs.clear();
    layer=-1;
}
}
extern "C" void ashenPresent(){auto& r=R();r.Flush();r.hasAppliedState=false;r.device.Present(sync);}
extern "C" void ashenVsync(int enabled){sync=enabled!=0;}
extern "C" unsigned ashenStreamInstances(const void* data,int bytes){
    auto& r=R();
    UINT baseElement=0;
    return r.vbo=r.frame.StreamAppend(r.instanceStream,r.instanceCapacity,r.instanceCursor,data,bytes,64,baseElement,16777216u);
}
void rlglInit(int w,int h){
    runtime=std::make_unique<Runtime>();
    auto& r=R();r.device.Open(static_cast<HWND>(GetWindowHandle()));r.width=w;r.height=h;
    DXGI_ADAPTER_DESC1 adapter{};
    Check(r.device.adapter->GetDesc1(&adapter),"Read active graphics adapter");
    std::printf("RENDERER: Direct3D 12 on %ls\n",adapter.Description);
    unsigned white=~0u;r.white=rlLoadTexture(&white,1,1,RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1);
    r.texture=r.white;r.frame.units[0]=r.white;
    r.basic=r.frame.NewMaterial(stagePath(nullptr,".vs.cso"),stagePath(nullptr,".ps.cso"));
    r.shader=r.batchShader=r.basic;
    r.basicLocations.fill(-1);
    r.basicLocations[RL_SHADER_LOC_VERTEX_POSITION]=0;r.basicLocations[RL_SHADER_LOC_VERTEX_TEXCOORD01]=1;
    r.basicLocations[RL_SHADER_LOC_VERTEX_COLOR]=3;
    r.basicLocations[RL_SHADER_LOC_MATRIX_MVP]=r.frame.Location(r.basic,"mvp");
    r.basicLocations[RL_SHADER_LOC_COLOR_DIFFUSE]=r.frame.Location(r.basic,"colDiffuse");
    r.basicLocations[RL_SHADER_LOC_MAP_ALBEDO]=r.frame.Location(r.basic,"texture0");
    float four[]{0,0,0,1};
    for(unsigned i=0;i<16;++i)rlSetVertexAttributeDefault(i,four,RL_SHADER_ATTRIB_VEC4,4);
}
void rlglClose(){runtime.reset();}
unsigned rlGetTextureIdDefault(){return R().white;}
unsigned rlGetShaderIdDefault(){return R().basic;}
int* rlGetShaderLocsDefault(){return R().basicLocations.data();}
unsigned rlLoadShaderCode(const char* vs,const char* ps){return R().frame.NewMaterial(stagePath(vs,".vs.cso"),stagePath(ps,".ps.cso"));}
void rlUnloadShaderProgram(unsigned id){
    if(id!=R().basic&&id<R().frame.materials.size())R().frame.materials[id].reset();
}
int rlGetLocationUniform(unsigned id,const char* name){return R().frame.Location(id,name);}
int rlGetLocationAttrib(unsigned id,const char* name){
    static const std::array<std::string_view,13> names{"vertexPosition","vertexTexCoord","vertexNormal","vertexColor","vertexTangent","vertexTexCoord2","vertexBoneIds","vertexBoneWeights","plantTransform","","","","headWeight"};
    auto& inputs=R().frame.AtMaterial(id).pipeline.vs.Inputs();
    for(unsigned i:inputs) if(i<names.size() && (names[i]==name || (i==8 && std::string_view(name)=="oldPosition")))return int(i);
    return -1;
}
void rlEnableShader(unsigned id){R().shader=id;}
void rlDisableShader(){R().shader=R().basic;}
void rlSetShader(unsigned id,int*){if(R().batchShader!=id){R().Flush();R().batchShader=id;}}
void rlSetUniform(int loc,const void* value,int type,int count){
    size_t size=type==RL_SHADER_UNIFORM_SAMPLER2D?4:4*(1+type%4);
    R().frame.Constant(R().shader,loc,value,size,count);
}
void rlSetUniformMatrices(int loc,const Matrix* mat,int count){
    if(loc<0||count<1)return;
    std::vector<float16> values(count);
    for(int i=0;i<count;++i)values[i]=MatrixToFloatV(mat[i]);
    R().frame.Constant(R().shader,loc,values.data(),64,count);
}
void rlSetUniformMatrix(int loc,Matrix mat){if(loc>=0){auto values=MatrixToFloatV(mat);R().frame.Constant(R().shader,loc,values.v,64);}}
void rlSetUniformSampler(int loc,unsigned tex){
    if(loc<0)return;
    auto& r=R();auto& mat=r.frame.AtMaterial(r.shader);
    int texIdx=mat.bindings.at(loc).textureIndex;
    if(texIdx<0)return;
    int unit=1;
    for(int i=0;i<int(mat.textures.size());++i)if(i!=texIdx)unit=std::max(unit,int(mat.textures[i].unit+1));
    if(mat.textures[texIdx].unit>0)unit=int(mat.textures[texIdx].unit);
    r.frame.units.at(unit)=tex;
    mat.textures[texIdx].unit=static_cast<unsigned>(unit);
}
unsigned rlLoadVertexArray(){
    auto& r=R();
    if(!r.freeArrays.empty()){
        unsigned id=r.freeArrays.back();r.freeArrays.pop_back();
        r.arrays[id]=VertexArray{};r.activeArrays[id]=true;return id;
    }
    unsigned id=static_cast<unsigned>(r.arrays.size());
    r.arrays.emplace_back();r.activeArrays.push_back(true);return id;
}
bool rlEnableVertexArray(unsigned id){auto& r=R();if(id>=r.arrays.size()||!r.activeArrays[id])return false;r.vao=id;return true;}
void rlDisableVertexArray(){R().vao=0;}
void rlUnloadVertexArray(unsigned id){
    auto& r=R();if(r.vao==id)r.vao=0;
    if(id>0&&id<r.arrays.size()&&r.activeArrays[id]){r.arrays[id]=VertexArray{};r.activeArrays[id]=false;r.freeArrays.push_back(id);}
}
unsigned rlLoadVertexBuffer(const void* data,int bytes,bool){R().vbo=R().frame.NewBuffer(data,bytes,false);return R().vbo;}
unsigned rlLoadVertexBufferElement(const void* data,int bytes,bool){auto id=R().frame.NewBuffer(data,bytes,true);rlEnableVertexBufferElement(id);return id;}
void rlEnableVertexBuffer(unsigned id){R().vbo=id;}
void rlDisableVertexBuffer(){R().vbo=0;}
void rlEnableVertexBufferElement(unsigned id){auto& vao=R().arrays[R().vao];vao.indices=id;++vao.version;}
void rlDisableVertexBufferElement(){rlEnableVertexBufferElement(0);}
void rlUnloadVertexBuffer(unsigned id){
    auto& f=R().frame;
    if(id>0&&id<f.buffers.size()&&f.buffers[id]){f.buffers[id].Reset();f.freeBuffers.push_back(id);++f.bufferEpoch;}
}
void rlUpdateVertexBuffer(unsigned id,const void* data,int bytes,int offset){R().frame.UpdateBuffer(id,offset,data,bytes);}
void rlUpdateVertexBufferElements(unsigned id,const void* data,int bytes,int offset){rlUpdateVertexBuffer(id,data,bytes,offset);}
void rlSetVertexAttribute(unsigned i,int n,int type,bool norm,int stride,int offset){
    static constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_UNKNOWN,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32G32_FLOAT,DXGI_FORMAT_R32G32B32_FLOAT,DXGI_FORMAT_R32G32B32A32_FLOAT};
    auto& vao=R().arrays[R().vao];++vao.version;
    auto& a=vao.attributes[i];
    a.buffer=R().vbo;a.offset=offset;a.stride=stride?stride:n*(type==RL_FLOAT?4:1);
    a.format=type==RL_FLOAT?formats[n]:norm?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UINT;
}
void rlSetVertexAttributeDivisor(unsigned i,int divisor){auto& vao=R().arrays[R().vao];vao.attributes[i].divisor=divisor;++vao.version;}
void rlEnableVertexAttribute(unsigned i){if(i<16){auto& vao=R().arrays[R().vao];vao.attributes[i].enabled=true;++vao.version;}}
void rlDisableVertexAttribute(unsigned i){if(i<16){auto& vao=R().arrays[R().vao];vao.attributes[i].enabled=false;++vao.version;}}
void rlSetVertexAttributeDefault(int i,const void* value,int type,int){
    if(i<0||i>=16)return;
    float v[]{0,0,0,1};std::memcpy(v,value,sizeof(float)*std::clamp(type+1,1,4));
    auto& r=R();auto& id=r.defaultStreams[i];
    if(id && std::memcmp(r.defaultValues[i].data(),v,16)==0)return;
    std::memcpy(r.defaultValues[i].data(),v,16);
    if(!id){id=r.frame.NewBuffer(v,16,false);++r.frame.bufferEpoch;}else r.frame.UpdateBuffer(id,0,v,16);
    r.frame.defaults[i]=r.frame.buffers[id].Get();
}
static void drawGeometry(int first,int count,int instances,bool indexed){
    auto& r=R();r.ApplyState();
    r.frame.Draw(r.shader,r.arrays[r.vao],first,count,instances,indexed,r.points?D3D11_PRIMITIVE_TOPOLOGY_POINTLIST:D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void rlDrawVertexArray(int offset,int count){drawGeometry(offset,count,1,false);}
void rlDrawVertexArrayElements(int offset,int count,const void* base){drawGeometry(offset+int(uintptr_t(base)/2),count,1,true);}
void rlDrawVertexArrayInstanced(int offset,int count,int instances){drawGeometry(offset,count,instances,false);}
void rlDrawVertexArrayElementsInstanced(int offset,int count,const void* base,int instances){drawGeometry(offset+int(uintptr_t(base)/2),count,instances,true);}
void rlSetTexture(unsigned id){R().texture=id?id:R().white;}
void rlActiveTextureSlot(int slot){R().activeUnit=slot;}
void rlEnableTexture(unsigned id){R().frame.units.at(R().activeUnit)=id;}
void rlDisableTexture(){rlEnableTexture(0);}
void rlEnableTextureCubemap(unsigned id){rlEnableTexture(id);}
void rlDisableTextureCubemap(){rlDisableTexture();}
void rlDrawRenderBatchActive(){R().Flush();}
bool rlCheckRenderBatchLimit(int n){if(R().batch.size()+n>=batchSize){R().Flush();return true;}return false;}
void rlBegin(int mode){R().primitive=mode;}
void rlEnd(){R().layer+=.00005f;}
void rlVertex3f(float x,float y,float z){
    auto& r=R();
    if(r.batch.size()>=batchSize && (r.runs.empty() || (r.batch.size()-r.runs.back().start)%(r.primitive==RL_QUADS?4:r.primitive==RL_LINES?2:3)==0))r.Flush();
    if(r.runs.empty()||r.runs.back().mode!=r.primitive||r.runs.back().texture!=r.texture)r.runs.push_back({r.primitive,r.texture,r.batch.size()});
    r.vertex.pos={x,y,z};if(r.current==&r.transform)r.vertex.pos=Vector3Transform(r.vertex.pos,r.transform);
    r.batch.push_back(r.vertex);
}
void rlVertex2f(float x,float y){rlVertex3f(x,y,R().layer);}
void rlVertex2i(int x,int y){rlVertex2f(float(x),float(y));}
void rlTexCoord2f(float u,float v){R().vertex.uv={u,v};}
void rlNormal3f(float x,float y,float z){R().vertex.normal={x,y,z};}
void rlColor4ub(unsigned char r,unsigned char g,unsigned char b,unsigned char a){R().vertex.color=r|(unsigned(g)<<8)|(unsigned(b)<<16)|(unsigned(a)<<24);}
void rlColor4f(float r,float g,float b,float a){rlColor4ub((unsigned char)(255*r),(unsigned char)(255*g),(unsigned char)(255*b),(unsigned char)(255*a));}
void rlColor3f(float r,float g,float b){rlColor4f(r,g,b,1);}
