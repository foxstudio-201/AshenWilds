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
void Ranges(std::span<const int> starts,std::span<const int> counts,bool indexed){
    if(starts.empty())return;
    auto& r=R();r.ApplyState();
    r.frame.Draw(r.shader,r.arrays.at(r.vao),starts[0],counts[0],1,indexed,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for(size_t i=1;i<starts.size();++i){
        if(indexed)r.device.context->DrawIndexed(counts[i],starts[i],0);
        else r.device.context->Draw(counts[i],starts[i]);
    }
}
void CopyPositions(unsigned from,unsigned to,int bytes){
    auto& r=R();
    D3D11_BOX box{0,0,0,UINT(bytes),1,1};
    r.device.context->CopySubresourceRegion(r.frame.buffers.at(to).Get(),0,0,0,0,r.frame.buffers.at(from).Get(),0,&box);
}
unsigned Volume(int dim,const unsigned char* data){return R().frame.images.AddVolume(dim,data);}
void UseVolume(unsigned id){rlEnableTexture(id);}
void RemoveVolume(unsigned id){rlUnloadTexture(id);}
void MipLimit(unsigned id,int last){
    auto& images=R().frame.images;auto* im=images.Get(id);if(!im)return;
    auto desc=im->sampling;desc.MaxLOD=float(last);images.SetSampling(id,desc);
}
}
