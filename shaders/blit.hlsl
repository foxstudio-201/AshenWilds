struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
VertexOutput vertexMain(uint id : SV_VertexID) {
    VertexOutput vertex;
    vertex.uv = float2((id << 1) & 2, id & 2);
    vertex.position = float4(vertex.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return vertex;
}
Texture2D sourceImage : register(t0);
SamplerState _sourceImage_sampler : register(s0);
cbuffer Blit : register(b0) { float4 sourceRect; };
float4 pixelMain(VertexOutput vertex) : SV_Target {
    return sourceImage.SampleLevel(_sourceImage_sampler, sourceRect.xy + vertex.uv * sourceRect.zw, 0);
}
