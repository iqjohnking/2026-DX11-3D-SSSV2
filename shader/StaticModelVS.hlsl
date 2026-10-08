// CPU の MatrixBufferData と同じ順序・配置。行ベクトルで World → View → Projection と変換する。
cbuffer WorldViewProjection : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};

struct VertexInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float3 Tangent : TANGENT;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    float2 Uv1 : TEXCOORD1;
};
struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};
PixelInput main(VertexInput input)
{
    PixelInput output;
    output.Position = mul(mul(mul(float4(input.Position, 1.0f), World), View), Projection);
    output.Color = input.Color;
    output.Uv = input.Uv;
    return output;
}
