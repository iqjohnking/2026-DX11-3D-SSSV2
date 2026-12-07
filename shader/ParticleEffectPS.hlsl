/// @file
/// @brief 粒子のテクスチャと頂点色を合成し、必要に応じて不透明物との交差を深度でぼかす。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D ParticleTexture : register(t0);
// 不透明な物の深度。SoftDistance が 0 の描画では読まない。
Texture2D<float> SceneDepth : register(t5);
SamplerState ParticleSampler : register(s0);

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

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    float ViewDepth : TEXCOORD1;
    float Erosion : TEXCOORD2;
};

float4 main(PixelInput input) : SV_TARGET
{
    // sRGB 画像のサンプルと頂点色はリニア値。HDR へ出し、sRGB 変換は Tone Mapping に任せる。
    const float4 sampled = ParticleTexture.Sample(ParticleSampler, input.Uv);
    float4 color = sampled * input.Color;
    float soft = 1.0f;
    if (SoftDistance > 0.0f)
    {
        // 深度バッファの値 d = _33 + _43 / z から、視点からの奥行き z へ戻す。
        const float depth = SceneDepth.Load(int3(input.Position.xy, 0));
        // 左手系の投影では _43 < 0、d - _33 < 0（d = 1 で z = far）。分母は負のまま 0 だけを避ける。
        const float sceneViewDepth = ProjectionZOffset / min(depth - ProjectionZScale, -1.0e-6f);
        soft = saturate((sceneViewDepth - input.ViewDepth) / SoftDistance);
    }
    if (ErosionEnabled > 0.5f)
    {
        // 画像の alpha を遮罩とし、門檻より上だけを不透明に描く。縁は約 1 画素で切り、地面との境も硬い線にする。
        const float mask = sampled.a * soft;
        color.a = input.Color.a * saturate((mask - input.Erosion) / max(fwidth(mask), 1.0e-4f));
    }
    else
    {
        color.a *= soft;
    }
    if (DebugGreenEnabled > 0.5f)
    {
        // 貼図の色を使わず、輪郭と透明な部分を残す。
        color.rgb = float3(0.0f, 3.0f, 0.0f);
        color.a = saturate(color.a * 3.0f);
    }
    return color;
}

/// @endcond
