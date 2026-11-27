// V1 の SU_Toon_AlphaDitherPS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"
#include "InstanceOverride.hlsli"

Texture2D g_Texture : register(t0);
#if defined(TERRAIN_BLEND)
Texture2D TerrainBlendTexture : register(t5);
cbuffer TerrainBlendBuffer : register(b10)
{
    float TerrainMaskScale;
    float TerrainMaskLow;
    float TerrainMaskHigh;
    float TerrainDistanceStart;
    float TerrainDistanceEnd;
    float TerrainFarUvScale;
    float TerrainOpacity;
    float TerrainSlopeShadeStrength;
    float TerrainSlopeShadeLow;
    float TerrainSlopeShadeHigh;
};

float TerrainHash(float2 position)
{
    return frac(sin(dot(position, float2(127.1f, 311.7f))) * 43758.5453f);
}

float TerrainNoise(float2 position)
{
    float2 cell = floor(position);
    float2 local = frac(position);
    float2 weight = local * local * (3.0f - 2.0f * local);
    float a = lerp(TerrainHash(cell), TerrainHash(cell + float2(1.0f, 0.0f)), weight.x);
    float b = lerp(TerrainHash(cell + float2(0.0f, 1.0f)), TerrainHash(cell + 1.0f), weight.x);
    return lerp(a, b, weight.y);
}
#endif
Texture2D g_DitherTexture : register(t1);
Texture2D g_FaceSDFTexture : register(t4);
SamplerState g_SamplerState : register(s0);
SamplerState g_FaceSDFSampler : register(s2);

cbuffer FaceSDFBuffer : register(b2)
{
    float4 FaceSDFForward;
    float4 FaceSDFRight;
    float4 FaceSDFUp;
    float FaceSDFEnabled;
    float FaceCastShadowEnabled;
    float FaceShadowSampleOffset;
    float FaceSDFPadding;
    // xyz は Head のワールド位置。外部の投影を調べる基準点。
    float4 FaceShadowOrigin;
};

cbuffer AlphaDitherBuffer : register(b7)
{
    float4 AlphaDitherCameraPosition;

    float AlphaDitherNearFadeEnd;
    float AlphaDitherNearFadeStart;

    float AlphaDitherFarFadeStart;
    float AlphaDitherFarFadeEnd;

    float AlphaDitherScreenWidth;
    float AlphaDitherScreenHeight;

    float AlphaDitherPatternSize;
    float AlphaDitherCameraOpacity;
};

struct ToonAreaParams
{
    float4 ShadowColor;
    float ShadowThreshold;
    float ShadowSmoothness;
    float MinLight;
    float IsTwoToneEnabled;
};

cbuffer ToonBuffer : register(b8)
{
    ToonAreaParams BodyToon;
    ToonAreaParams FaceToon;
};

float ComputeFadeFactor(float startDistance, float endDistance, float currentDistance)
{
    float range = max(endDistance - startDistance, 0.0001f);
    return saturate((currentDistance - startDistance) / range);
}

void ApplyAlphaDither(PixelInput input, float baseAlpha)
{
    float distanceToCamera = length(input.WorldPosition - AlphaDitherCameraPosition.xyz);
    float nearFade = ComputeFadeFactor(
        AlphaDitherNearFadeEnd,
        AlphaDitherNearFadeStart,
        distanceToCamera);
    float farFade = 1.0f - ComputeFadeFactor(
        AlphaDitherFarFadeStart,
        AlphaDitherFarFadeEnd,
        distanceToCamera);
    float fade = min(nearFade, AlphaDitherCameraOpacity);
    float alpha = baseAlpha * fade * farFade;
    if (OutlineDrawingEnabled > 0.5f && alpha <= 0.0f)
    {
        discard;
    }

    float2 screenUV = input.ClipPosition.xy / input.ClipPosition.w;
    screenUV = screenUV * 0.5f + 0.5f;
    float ditherTileSize = max(AlphaDitherPatternSize, 1.0f);
    float2 screenSize = float2(AlphaDitherScreenWidth, AlphaDitherScreenHeight);
    float2 ditherUV = screenUV * (screenSize / ditherTileSize);
    float dither = g_DitherTexture.Sample(g_SamplerState, ditherUV).r;
    if (alpha < dither)
    {
        discard;
    }
}

float3 ApplyToon(
    float3 baseLit,
    float halfLambert,
    float shadowVisibility,
    ToonAreaParams toon)
{

    float litInput = max(halfLambert * shadowVisibility, toon.MinLight);

    float shadowFactor = smoothstep(
        toon.ShadowThreshold - toon.ShadowSmoothness,
        toon.ShadowThreshold + toon.ShadowSmoothness,
        litInput);

    float3 litColor = baseLit * Light.Diffuse.rgb;
    float3 shadowColor = baseLit * toon.ShadowColor.rgb;

    float3 toonColor = lerp(shadowColor, litColor, shadowFactor);
    toonColor += baseLit * Light.Ambient.rgb;

    return toonColor;
}

float ComputeFaceSDFLighting(float2 uv, float3 lightDirection)
{
    
    float3 horizontalLight = lightDirection -
        dot(lightDirection, FaceSDFUp.xyz) * FaceSDFUp.xyz;
    float lengthSquared = dot(horizontalLight, horizontalLight);
    horizontalLight = lengthSquared > 1.0e-6f
        ? horizontalLight * rsqrt(max(lengthSquared, 1.0e-6f))
        : FaceSDFForward.xyz;

    float2 sdfChannels = g_FaceSDFTexture.Sample(g_FaceSDFSampler, uv).rg;
    float sdf = dot(horizontalLight, FaceSDFRight.xyz) >= 0.0f
        ? sdfChannels.r : sdfChannels.g;
    float facingLight = dot(horizontalLight, FaceSDFForward.xyz);
    
    return saturate(facingLight * 0.5f + sdf * 0.5f + 0.25f);
}

// 顔の自己陰影は SDF に任せ、他の物体による投影だけを頭部付近の一点で調べる。
// 取得点は頭から光源方向へずらし、自分の髪や頭に遮られないようにする。
float ComputeFaceCastShadowVisibility(float3 lightDirection)
{
    float visibility = 1.0f;
    if (FaceCastShadowEnabled > 0.5f)
    {
        visibility = ComputePointShadowVisibility(FaceShadowOrigin.xyz + lightDirection * FaceShadowSampleOffset);
    }
    return visibility;
}

float3 ApplyFaceSDF(float3 baseLit, float sdfLighting)
{

    float styleSmoothness = clamp(FaceToon.ShadowSmoothness, 0.0f, 0.001f);
    float pixelSmoothness = 0.5f * fwidth(sdfLighting);
    float smoothness = max(max(styleSmoothness, pixelSmoothness), 0.0001f);
    float shadowFactor = smoothstep(
        FaceToon.ShadowThreshold - smoothness,
        FaceToon.ShadowThreshold + smoothness,
        sdfLighting);
    float3 litColor = baseLit * Light.Diffuse.rgb;
    float3 shadowColor = baseLit * FaceToon.ShadowColor.rgb;
    return lerp(shadowColor, litColor, shadowFactor) + baseLit * Light.Ambient.rgb;
}

float4 main(in PixelInput input) : SV_Target
{
    float4 baseColor = Material.TextureEnable
        ? g_Texture.Sample(g_SamplerState, input.Uv)
        : float4(1.0f, 1.0f, 1.0f, 1.0f);

#if defined(BUILDING_ALPHA_CUTOUT)
    clip(baseColor.a - 0.5f);
#endif

#if defined(TERRAIN_BLEND)
    float mask = smoothstep(TerrainMaskLow, TerrainMaskHigh, TerrainNoise(input.WorldPosition.xz * TerrainMaskScale)) * TerrainOpacity;
    float3 nearSand = lerp(baseColor.rgb, TerrainBlendTexture.Sample(g_SamplerState, input.Uv).rgb, mask);
    float2 farUv = input.Uv * TerrainFarUvScale;
    float3 farSand = lerp(g_Texture.Sample(g_SamplerState, farUv).rgb,
        TerrainBlendTexture.Sample(g_SamplerState, farUv).rgb, mask);
    float cameraDistance = distance(input.WorldPosition, AlphaDitherCameraPosition.xyz);
    float distanceBlend = smoothstep(TerrainDistanceStart, TerrainDistanceEnd, cameraDistance);
    baseColor.rgb = lerp(nearSand, farSand, distanceBlend);
#endif

    if (OutlineDrawingEnabled > 0.5f)
    {
        float4 outlineColor = OutlineColor;
        outlineColor.a *= baseColor.a * Material.Diffuse.a * input.Color.a;
        outlineColor = ApplyInstanceOverride(outlineColor);
        // 完全透明な髪・衣服の texel は、外輪郭にも残さない。
        clip(outlineColor.a - 0.0001f);
        ApplyAlphaDither(input, outlineColor.a);
        return outlineColor;
    }

    float3 normal = normalize(input.Normal);
    float3 lightDirection = normalize(-Light.Direction.xyz);
    float ndotl = dot(normal, lightDirection);
    float halfLambert = ndotl * 0.5f + 0.5f;

    float3 baseLit = baseColor.rgb * Material.Diffuse.rgb;
    float shadowVisibility = ComputeShadowVisibility(input.WorldPosition, normal);
    // 顔は MAT_FaceSDF 材質だけで判定する。条件は描画単位で一定なので分岐で fwidth を使える。
    float3 toonColor;
    if (Material.FaceSDFEnable)
    {
        if (FaceSDFEnabled > 0.5f)
        {
            // 身体の Half-Lambert × 投影と同じく、閾値判定の前に投影の可視度を掛ける。
            float sdfLighting = ComputeFaceSDFLighting(input.FaceUv, lightDirection)
                * ComputeFaceCastShadowVisibility(lightDirection);
            toonColor = ApplyFaceSDF(baseLit, sdfLighting);
        }
        else
        {
            toonColor = ApplyToon(baseLit, halfLambert, shadowVisibility, FaceToon);
        }
    }
    else
    {
        toonColor = ApplyToon(baseLit, halfLambert, shadowVisibility, BodyToon);
    }

    float4 color;
    color.rgb = toonColor + Material.Emissive.rgb;
#if defined(TERRAIN_BLEND)
    // 投影は Toon の計算に任せ、斜面の向きで明るさを緩やかに変える。
    float slopeLight = smoothstep(TerrainSlopeShadeLow, TerrainSlopeShadeHigh, halfLambert);
    color.rgb *= lerp(1.0f - TerrainSlopeShadeStrength, 1.0f, slopeLight);
#endif
    if (BodyToon.IsTwoToneEnabled > 0.5f)
    {
        // タイトルでは材質色を使わず、法線による二色だけで形を示す。
        color.rgb = lerp(BodyToon.ShadowColor.rgb, Light.Diffuse.rgb,
            step(BodyToon.ShadowThreshold, halfLambert));
    }
    color.a = baseColor.a * Material.Diffuse.a * input.Color.a;
    color = ApplyInstanceOverride(color);

    ApplyAlphaDither(input, color.a);
    // HDR 描画先へリニア値を書き、sRGB への変換は ToneMappingPS で行う。
    return color;
}
