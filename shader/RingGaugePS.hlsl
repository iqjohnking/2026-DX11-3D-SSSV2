/// @file
/// @brief 漸変画像と割合を比べ、真上から時計回りに満ちる輪を頂点色で描く。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// R は真上 0・真下 1 で左右対称の角度、G は中心 0・画像の端 1 の距離。
// 角度を左右で折り返しておくと、真上で値が 1 から 0 へ飛ばず、線形補間しても継ぎ目が出ない。
Texture2D RingGradient : register(t0);
SamplerState TextureSampler : register(s0);

// 輪郭を滑らかにする余白を残すため、輪の外周は画像の端より内側に置く。C++ の kOuterRadius と同じ値。
static const float kOuterRadius = 0.96f;

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    // x は満ちている割合、y は輪の内周（外周を 1 とする）。
    float2 Parameters : TEXCOORD1;
};

float4 main(PixelInput input) : SV_TARGET
{
    float2 gradient = RingGradient.Sample(TextureSampler, input.Uv).rg;

    float halfTurn = gradient.r * 0.5f;
    float clockwise = input.Uv.x >= 0.5f ? halfTurn : 1.0f - halfTurn;
    float angleWidth = max(fwidth(halfTurn), 1.0e-4f);
    // 0 で完全に空、1 で完全に満ちるよう、境目のぼかし幅だけ閾値を広げる。
    float threshold = input.Parameters.x * (1.0f + angleWidth) - angleWidth * 0.5f;
    float fill = saturate((threshold - clockwise) / angleWidth + 0.5f);

    float radiusWidth = max(fwidth(gradient.g), 1.0e-4f);
    float outer = saturate((kOuterRadius - gradient.g) / radiusWidth + 0.5f);
    float inner = saturate((gradient.g - kOuterRadius * input.Parameters.y) / radiusWidth + 0.5f);

    // SpritePS と同じく頂点色はリニア値。UNORM 画面へ出す前に sRGB へ戻す。
    float3 c = saturate(input.Color.rgb);
    float3 srgb = lerp(c * 12.92f, 1.055f * pow(c, 1.0f / 2.4f) - 0.055f, step(0.0031308f, c));
    return float4(srgb, input.Color.a * fill * outer * inner);
}

/// @endcond
