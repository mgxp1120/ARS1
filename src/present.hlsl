Texture2D<float4> SourceTexture : register(t0);
SamplerState LinearClampSampler : register(s0);

struct VertexOutput
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

VertexOutput VSMain(uint vertexId : SV_VertexID)
{
    VertexOutput output;

    // Full-screen oversized triangle. UVs span [0, 2] and are clamped by the sampler.
    const float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.Position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.TexCoord = uv;
    return output;
}

float4 PSMain(VertexOutput input) : SV_Target
{
    return SourceTexture.Sample(LinearClampSampler, input.TexCoord);
}
