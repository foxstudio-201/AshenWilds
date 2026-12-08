#include "DirectRL.h"
#include "render/GraphicsCommands.h"
using namespace ashen::dx;
namespace gfx {
bool SupportsDepthRegionClear(){return R().device.depthRectContext.Get()!=nullptr;}
void ClearDepthRegion(int x,int y,int width,int height){
    R().frame.ClearDepthRegion({x,y,x+width,y+height});
}
struct Fence { ComPtr<ID3D11Query> query; };
Fence* InsertFence(){
    auto fence=std::make_unique<Fence>();
    D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};
    Check(R().device.raster->CreateQuery(&desc,&fence->query),"Create terrain fence");
    R().device.context->End(fence->query.Get());
    return fence.release();
}
bool Ready(Fence* fence){
    auto status=R().device.context->GetData(fence->query.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH);
    Check(status,"Read terrain fence");return status==S_OK;
}
void Release(Fence* fence){delete fence;}
void Ranges(std::span<const int> starts,std::span<const int> counts,bool indexed,bool sameMaterial){
    if(starts.empty())return;
    auto& r=R();
    size_t first=0;
    if(sameMaterial){
        auto& pipeline=r.frame.AtMaterial(r.shader).pipeline;
        pipeline.Vertices(r.arrays[r.vao],r.frame.buffers,r.frame.defaults,r.frame.bufferEpoch);
    }else{
        r.ApplyState();
        r.frame.Draw(r.shader,r.arrays[r.vao],starts[0],counts[0],1,indexed,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        first=1;
    }
    for(size_t i=first;i<starts.size();++i){
        if(indexed)r.device.context->DrawIndexed(counts[i],starts[i],0);
        else r.device.context->Draw(counts[i],starts[i]);
    }
}
void DrawInstancedFoliage(unsigned vaoId,int elementCount,bool indexed,const float* transforms,int instances,bool sameMaterial){
    if(instances<=0||!vaoId||elementCount<=0)return;
    auto& r=R();
    UINT firstInstance=0;
    UINT vbo=r.frame.StreamAppend(r.instanceStream,r.instanceCapacity,r.instanceCursor,
                                  transforms,UINT(instances*64),64,firstInstance,16777216u);
    auto& vao=r.arrays[vaoId];
    const bool hadEnabled=vao.attributes[8].enabled;
    const UINT baseOffset=firstInstance*64u;
    if(vao.attributes[8].buffer!=vbo||!vao.attributes[8].enabled||vao.attributes[8].divisor!=1){
        for(unsigned i=0;i<4;++i){
            vao.attributes[8+i]={vbo,64u,baseOffset+UINT(i*16),1,DXGI_FORMAT_R32G32B32A32_FLOAT,true};
        }
        ++vao.version;
    }else if(vao.attributes[8].offset!=baseOffset){
        for(unsigned i=0;i<4;++i){
            vao.attributes[8+i].offset=baseOffset+UINT(i*16);
            vao.cachedOffsets[8+i]=baseOffset+UINT(i*16);
        }
    }
    const UINT count=UINT(elementCount);
    if(sameMaterial){
        auto& pipeline=r.frame.AtMaterial(r.shader).pipeline;
        pipeline.Vertices(vao,r.frame.buffers,r.frame.defaults,r.frame.bufferEpoch);
        if(indexed)r.device.context->DrawIndexedInstanced(count,UINT(instances),0,0,0);
        else r.device.context->DrawInstanced(count,UINT(instances),0,0);
    }else{
        r.ApplyState();
        auto& material=r.frame.AtMaterial(r.shader);
        auto& pipeline=material.pipeline;
        int offscreen=r.frame.boundTarget!=0;
        float height=offscreen?0.0f:float(r.device.Height());
        if(material.offscreenField)pipeline.vs.SetField(*material.offscreenField,&offscreen,sizeof(offscreen));
        if(material.windowHeightField)pipeline.ps.SetField(*material.windowHeightField,&height,sizeof(height));
        auto* ctx=r.device.context.Get();
        for(const auto& tex:material.textures){
            auto* image=r.frame.images.Get(r.frame.units[tex.unit]);
            auto* view=image?image->view.Get():nullptr;
            auto* sampler=image?image->sampler.Get():nullptr;
            if(tex.hasVs){
                if(tex.vsSlot.texture>=r.device.lastVsSrv.size()||r.device.lastVsSrv[tex.vsSlot.texture]!=view){
                    ctx->VSSetShaderResources(tex.vsSlot.texture,1,&view);
                    if(tex.vsSlot.texture<r.device.lastVsSrv.size())r.device.lastVsSrv[tex.vsSlot.texture]=view;
                }
                if(tex.vsSlot.sampler!=UINT_MAX&&(tex.vsSlot.sampler>=r.device.lastVsSamp.size()||r.device.lastVsSamp[tex.vsSlot.sampler]!=sampler)){
                    ctx->VSSetSamplers(tex.vsSlot.sampler,1,&sampler);
                    if(tex.vsSlot.sampler<r.device.lastVsSamp.size())r.device.lastVsSamp[tex.vsSlot.sampler]=sampler;
                }
            }
            if(tex.hasPs){
                if(tex.psSlot.texture>=r.device.lastPsSrv.size()||r.device.lastPsSrv[tex.psSlot.texture]!=view){
                    ctx->PSSetShaderResources(tex.psSlot.texture,1,&view);
                    if(tex.psSlot.texture<r.device.lastPsSrv.size())r.device.lastPsSrv[tex.psSlot.texture]=view;
                }
                if(tex.psSlot.sampler!=UINT_MAX&&(tex.psSlot.sampler>=r.device.lastPsSamp.size()||r.device.lastPsSamp[tex.psSlot.sampler]!=sampler)){
                    ctx->PSSetSamplers(tex.psSlot.sampler,1,&sampler);
                    if(tex.psSlot.sampler<r.device.lastPsSamp.size())r.device.lastPsSamp[tex.psSlot.sampler]=sampler;
                }
            }
        }
        pipeline.Vertices(vao,r.frame.buffers,r.frame.defaults,r.frame.bufferEpoch);
        pipeline.vs.Bind(r.device);
        pipeline.ps.Bind(r.device);
        if(r.device.lastTopology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST){
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            r.device.lastTopology=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        }
        if(indexed)ctx->DrawIndexedInstanced(count,UINT(instances),0,0,0);
        else ctx->DrawInstanced(count,UINT(instances),0,0);
    }
    if(!hadEnabled){
        for(unsigned i=0;i<4;++i)vao.attributes[8+i].enabled=false;
        ++vao.version;
    }
}
void CopyPositions(unsigned from,unsigned to,int bytes){
    auto& r=R();
    D3D11_BOX box{0,0,0,UINT(bytes),1,1};
    r.device.context->CopySubresourceRegion(r.frame.buffers[to].Get(),0,0,0,0,r.frame.buffers[from].Get(),0,&box);
}
unsigned Volume(int dim,const unsigned char* data){return R().frame.images.AddVolume(dim,data);}
void UseVolume(unsigned id){rlEnableTexture(id);}
void RemoveVolume(unsigned id){rlUnloadTexture(id);}
void MipLimit(unsigned id,int last){
    auto& images=R().frame.images;auto* im=images.Get(id);if(!im)return;
    auto desc=im->sampling;desc.MaxLOD=float(last);images.SetSampling(id,desc);
}
}
