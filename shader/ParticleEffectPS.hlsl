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
    float Padding0;
    float ProjectionZScale;
    float ProjectionZOffset;
    float2 Padding1;
};

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    float ViewDepth : TEXCOORD1;
};

float4 main(PixelInput input) : SV_TARGET
{
    // sRGB 画像のサンプルと頂点色はリニア値。HDR へ出し、sRGB 変換は Tone Mapping に任せる。
    float4 color = ParticleTexture.Sample(ParticleSampler, input.Uv) * input.Color;
    if (SoftDistance > 0.0f)
    {
        // 深度バッファの値 d = _33 + _43 / z から、視点からの奥行き z へ戻す。
        const float depth = SceneDepth.Load(int3(input.Position.xy, 0));
        const float sceneViewDepth = ProjectionZOffset / max(depth - ProjectionZScale, 1.0e-6f);
        color.a *= saturate((sceneViewDepth - input.ViewDepth) / SoftDistance);
    }
    return color;
}
