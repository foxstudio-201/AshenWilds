RaytracingAccelerationStructure landscape : register(t0);
Texture2D<float> depth : register(t1);
RWTexture2D<float4> hdr : register(u0);
cbuffer View : register(b0) { column_major float4x4 inverseVP; float3 sun; uint width; uint height; };
float3 position(uint2 pixel,float z) {
    float2 ndc=(pixel+.5)/float2(width,height)*2.-1.;
    float4 w=mul(inverseVP,float4(ndc,z*2.-1.,1.));
    return w.xyz/w.w;
}
[numthreads(8,8,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint2 p=tid.xy;
    if(p.x>=width||p.y>=height)return;
    float z=depth[p];
    if(z>=.999985)return;
    float3 pos=position(p,z);
    uint2 px=uint2(min(p.x+1,width-1),p.y),py=uint2(p.x,min(p.y+1,height-1));
    float3 normal=normalize(cross(position(px,depth[px])-pos,position(py,depth[py])-pos));
    float visibility=length(sun);
    if(visibility<.001)return;
    float3 dir=sun/visibility;
    RayDesc ray;ray.Origin=pos+normal*.027+dir*.025;ray.Direction=dir;ray.TMin=.02;ray.TMax=36.;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH|RAY_FLAG_FORCE_OPAQUE> query;
    query.TraceRayInline(landscape,0,255,ray);
    while(query.Proceed()){}
    if(query.CommittedStatus()==COMMITTED_TRIANGLE_HIT){
        float fade=visibility*saturate(1.-query.CommittedRayT()/36.);
        float4 color=hdr[p];
        hdr[p]=float4(color.rgb*(1.-fade*float3(.32,.29,.25)),color.a);
    }
}
