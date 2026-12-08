/// @file
/// @brief CPU と同じ行優先の行列でスプライトの頂点を変換し、色と UV を渡す。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// CPU の行列配置に合わせ、転置せず行ベクトルで変換する。
cbuffer WorldViewProjection : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};

// 既存 Shader の Vertex3D 入力レイアウトを使用する。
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
    float2 Uv1 : TEXCOORD1;
};
PixelInput main(VertexInput input)
{
    PixelInput output;
    output.Position = mul(mul(mul(float4(input.Position, 1.0f), World), View), Projection);
    output.Color = input.Color;
    output.Uv = input.Uv;
    output.Uv1 = input.Uv1;
    return output;
}

/// @endcond
