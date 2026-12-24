/// @file
/// @brief 剣の軌跡の内側だけ、背景の HDR 色をずらして明るくし、一定の光を足す。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D TrailMask : register(t0);
Texture2D SceneColor : register(t8);
Texture2D<float> SceneDepth : register(t9);
SamplerState ClampSampler : register(s0);

cbuffer TrailRefraction : register(b0)
{
    float DistortionPixels;
    float BrightnessGain;
    float AddedLight;
    float Padding;
};

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    float RibbonProgress : TEXCOORD1;
};

float4 main(PixelInput input) : SV_TARGET
{
    // 帯の幅と長さの両端でずれをゼロにし、外側の背景へつなぐ。
    float2 ribbonUv = saturate(float2(input.Uv.y, input.RibbonProgress));
    float2 edgeWeight = smoothstep(0.0f, 1.0f, 4.0f * ribbonUv * (1.0f - ribbonUv));
    float offsetPixels = DistortionPixels * edgeWeight.x * edgeWeight.y;

    uint width, height;
    SceneColor.GetDimensions(width, height);
    // 右側の二画素を線形補間し、手前の物体がある画素だけ元の位置の色で置き換える。
    // 補間してから深度を判定すると、輪郭の手前側の色が混ざる。
    int2 origin = int2(input.Position.xy);
    int lastX = int(width) - 1;
    float sampleX = clamp(float(origin.x) + offsetPixels, 0.0f, float(lastX));
    int2 left = int2(int(sampleX), origin.y);
    int2 right = int2(min(left.x + 1, lastX), origin.y);
    float leftDepth = SceneDepth.Load(int3(left, 0));
    float rightDepth = SceneDepth.Load(int3(right, 0));
    int2 leftSource = leftDepth < input.Position.z ? origin : left;
    int2 rightSource = rightDepth < input.Position.z ? origin : right;
    float3 leftColor = SceneColor.Load(int3(leftSource, 0)).rgb;
    float3 rightColor = SceneColor.Load(int3(rightSource, 0)).rgb;
    float3 background = lerp(leftColor, rightColor, frac(sampleX));
    float opacity = TrailMask.Sample(ClampSampler, input.Uv).a * input.Color.a;
    // 倍率だけでは暗い背景で見えず、明るい背景で白く飛ぶ。一定の光で背景による差を小さくする。
    return float4(background * (1.0f + BrightnessGain) + AddedLight, opacity);
}
/// @endcond
