/// @file
/// @brief 深度から復元したワールド位置へ、上から地面用の円形画像を投影する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D DecalTexture : register(t0);
Texture2D<float> DepthTexture : register(t1);
SamplerState DecalSampler : register(s0);

// GroundDecalPass の DecalBuffer と同じ並び。
cbuffer GroundDecalBuffer : register(b10)
{
    row_major float4x4 InverseViewProjection;
    float4 Color;
    float3 Center;
    float Radius;
    float2 UvPosition;
    float2 UvSize;
    float HalfHeight;
    float3 Padding;
};

// 画面の深度から世界の位置を戻し、中心の真上から見た円の中なら画像を貼る。地形の起伏に沿って映る。
float4 main(float4 position : SV_Position) : SV_Target
{
    float depth = DepthTexture.Load(int3(position.xy, 0));
    float width, height;
    DepthTexture.GetDimensions(width, height);
    float2 screenUv = position.xy / float2(width, height);
    float4 clip = mul(float4(screenUv.x * 2.0f - 1.0f, 1.0f - screenUv.y * 2.0f, depth, 1.0f), InverseViewProjection);
    float3 world = clip.xyz / clip.w;
    // 面の向きは隣の画素との差から求める。discard より前に計算する。
    float3 normal = normalize(cross(ddy(world), ddx(world)));
    if (depth >= 1.0f)
    {
        discard;
    }
    float3 local = world - Center;
    float2 plane = local.xz / (Radius * 2.0f) + 0.5f;
    if (abs(local.y) > HalfHeight || any(plane < 0.0f) || any(plane > 1.0f))
    {
        discard;
    }
    float4 color = DecalTexture.Sample(DecalSampler, UvPosition + plane * UvSize) * Color;
    // 立った面（脚・壁）には貼らず、上下の端は切り口を見せずに薄める。
    color.a *= smoothstep(0.55f, 0.75f, abs(normal.y));
    color.a *= 1.0f - smoothstep(0.7f, 1.0f, abs(local.y) / HalfHeight);
    // 後処理後の UNORM 画面へ出すため、SpritePS と同じく RGB を sRGB へ戻す。
    float3 linearColor = saturate(color.rgb);
    color.rgb = float3(
        linearColor.r <= 0.0031308f ? linearColor.r * 12.92f : 1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f,
        linearColor.g <= 0.0031308f ? linearColor.g * 12.92f : 1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f,
        linearColor.b <= 0.0031308f ? linearColor.b * 12.92f : 1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return color;
}

/// @endcond
