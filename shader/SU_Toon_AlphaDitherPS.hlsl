// V1 の SU_Toon_AlphaDitherPS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"
#include "InstanceOverride.hlsli"

Texture2D g_Texture : register(t0);
Texture2D g_DitherTexture : register(t1);
Texture2D g_AreaMaskTexture : register(t2);
Texture2D g_FaceSDFTexture : register(t4);
SamplerState g_SamplerState : register(s0);
SamplerState g_FaceSDFSampler : register(s2);

cbuffer FaceSDFBuffer : register(b2)
{
    float4 FaceSDFForward;
    float4 FaceSDFRight;
    float4 FaceSDFUp;
    float FaceSDFEnabled;
    float3 FaceSDFPadding;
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
    float AlphaDitherPadding;
};

struct ToonAreaParams
{
    float4 ShadowColor;
    float ShadowThreshold;
    float ShadowSmoothness;
    float MinLight;
    float Padding;
};

cbuffer ToonBuffer : register(b8)
{
    ToonAreaParams BodyToon;
    ToonAreaParams FaceToon;

    float MaskThreshold;
    float MaskSmoothness;
    float UseAreaMask;
    float ShowAreaMask;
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
    float alpha = baseAlpha * nearFade * farFade;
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

    if (OutlineDrawingEnabled > 0.5f)
    {
        float4 outlineColor = OutlineColor;
        outlineColor.a *= baseColor.a * Material.Diffuse.a * input.Color.a;
        outlineColor = ApplyInstanceOverride(outlineColor);
        // 完全透明な髪・衣服の texel は、外輪郭にも残さない。
        clip(outlineColor.a - 0.0001f);
        ApplyAlphaDither(input, outlineColor.a);
        return EncodeOutputColor(outlineColor);
    }

    float3 normal = normalize(input.Normal);
    float3 lightDirection = normalize(-Light.Direction.xyz);
    float ndotl = dot(normal, lightDirection);
    float halfLambert = ndotl * 0.5f + 0.5f;

    float3 baseLit = baseColor.rgb * Material.Diffuse.rgb;
    float shadowVisibility = ComputeShadowVisibility(input.WorldPosition, normal);
    float3 bodyToon = ApplyToon(baseLit, halfLambert, shadowVisibility, BodyToon);
    bool useFaceSDF = FaceSDFEnabled > 0.5f;
    float3 faceToon;
    if (useFaceSDF)
    {
        faceToon = ApplyFaceSDF(baseLit, ComputeFaceSDFLighting(input.FaceUv, lightDirection));
    }
    else
    {
        faceToon = ApplyToon(baseLit, halfLambert, shadowVisibility, FaceToon);
    }

    float faceWeight = useFaceSDF && Material.FaceSDFEnable ? 1.0f : 0.0f;
    float mask = 0.0f;
    if (UseAreaMask > 0.5f)
    {
        mask = g_AreaMaskTexture.Sample(g_SamplerState, input.Uv).r;
        if (ShowAreaMask > 0.5f)
        {
            return EncodeOutputColor(float4(mask, mask, mask, 1.0f));
        }

        float lower = clamp(MaskThreshold - MaskSmoothness, 0.0f, 0.9999f);
        float upper = clamp(MaskThreshold + MaskSmoothness, lower + 0.0001f, 1.0f);
        faceWeight = smoothstep(lower, upper, mask);
    }

    float3 toonColor = lerp(bodyToon, faceToon, faceWeight);

    float4 color;
    color.rgb = toonColor + Material.Emissive.rgb;
    color.a = baseColor.a * Material.Diffuse.a * input.Color.a;
    color = ApplyInstanceOverride(color);

    ApplyAlphaDither(input, color.a);
    return EncodeOutputColor(color);
}
