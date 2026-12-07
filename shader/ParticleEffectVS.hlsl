/// @file
/// @brief ワールド座標の板ポリゴンと、簡易モデルを使う粒子を共通の入力形式から変換する。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// 粒子の板（まとめて描く、頂点はワールド座標）と低モデルの共通 VS。
// CPU の行列配置に合わせ、転置せず行ベクトルで変換する。
cbuffer WorldViewProjection : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};

// ParticleManager::DrawConstants と同じ並び。
cbuffer ParticleDraw : register(b11)
{
    float4 Tint;
    float2 UvOffset;
    float SoftDistance;
    float ErosionEnabled;
    float ProjectionZScale;
    float ProjectionZOffset;
    float DebugGreenEnabled;
    float Padding1;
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
    // 視点からの奥行き。柔らかい縁で不透明な物との距離を比べる。
    float ViewDepth : TEXCOORD1;
    // 侵蝕の門檻（板の Uv1.x）。ErosionEnabled が 0 の描画では読まない。
    float Erosion : TEXCOORD2;
};

PixelInput main(VertexInput input)
{
    PixelInput output;
    const float4 viewPosition = mul(mul(float4(input.Position, 1.0f), World), View);
    output.Position = mul(viewPosition, Projection);
    output.Color = input.Color * Tint;
    output.Uv = input.Uv + UvOffset;
    output.ViewDepth = viewPosition.z;
    output.Erosion = input.Uv1.x;
    return output;
}

/// @endcond
