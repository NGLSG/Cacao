struct VertexInput {
    float2 position : POSITION0;
    float2 uv : TEXCOORD0;
    float2 offset : TEXCOORD1;
    float2 scale : TEXCOORD2;
    float depth : TEXCOORD3;
    float4 tint : COLOR0;
};
struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 tint : COLOR0;
};
Texture2D<float4> sourceA : register(t0);
SamplerState samplerA : register(s1);
cbuffer Globals : register(b2) { float4 globalTint; };
Texture2D<float4> sourceB : register(t3);
SamplerState samplerB : register(s4);
[shader("vertex")]
VertexOutput portableVS(VertexInput v) {
    VertexOutput o;
    o.position=float4(v.position*v.scale+v.offset,v.depth,1);
    o.uv=v.uv;
    o.tint=v.tint;
    return o;
}
[shader("fragment")]
float4 portablePS(VertexOutput v) : SV_Target0 {
    return (sourceA.Sample(samplerA,v.uv)*0.625 + sourceB.Sample(samplerB,v.uv+float2(1.15,-0.20))*0.375) * globalTint * v.tint;
}
