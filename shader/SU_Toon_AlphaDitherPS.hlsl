/// @file
/// @brief Toon の段階陰影、顔 SDF、投影、輪郭、距離ディザをモデルの描画に適用する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// V1 の SU_Toon_AlphaDitherPS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"
#include "InstanceOverride.hlsli"
#if defined(PLATFORM_ATLAS)
#include "PlatformAtlasSampling.hlsli"
#endif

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
    float TerrainVariationScale;
    float TerrainVariationStrength;
    float3 TerrainVariationLowTint;
    float TerrainVariationHeightLow;
    float3 TerrainVariationHighTint;
    float TerrainVariationHeightHigh;
    float3 TerrainSlopeShadeTint;
    float TerrainPadding;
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
#if defined(BUILDING_ALPHA_CUTOUT)
// 面全体に重ねる砂ぼこり。アルファが濃さ。
Texture2D DustSideTexture : register(t8);
Texture2D DustTopTexture : register(t9);
// BuildingDustSettings と同じ並び。
cbuffer BuildingDustBuffer : register(b10)
{
    float DustSideStrength;
    float DustTopStrength;
    float DustWidth;
    float DustHeight;
};
#endif
Texture2D g_DitherTexture : register(t1);
Texture2D g_FaceSDFTexture : register(t4);
// 基本色と同じ UV の顔の範囲（白＝顔）。未設定の描画では黒として読まれ、影響しない。
Texture2D g_FaceMaskTexture : register(t7);
SamplerState g_SamplerState : register(s0);
SamplerState g_FaceSDFSampler : register(s2);
#if defined(TERRAIN_BLEND)
// 玩家の周りの足跡。R は凹み、G は縁の盛り上がり（FootprintMap）。未設定の場面では範囲 0 で使わない。
Texture2D<float2> FootprintTexture : register(t6);
cbuffer FootprintBuffer : register(b12)
{
    float2 FootprintOrigin;
    float FootprintTexelSize;
    float FootprintWindowSize;
    float FootprintDepth;
    float FootprintRimHeight;
    float FootprintDarken;
#if defined(FOOTPRINT_GIZMO)
    float FootprintDebugCoverage;
#else
    float FootprintPadding;
#endif
};

// 足跡の高さ（m）。縁は凹みの中では消し、溝の内側に盛り上がりを残さない。
float FootprintHeight(float2 uv)
{
    float2 value = FootprintTexture.SampleLevel(g_SamplerState, uv, 0);
    return value.g * FootprintRimHeight * (1.0f - value.r) - value.r * FootprintDepth;
}
#endif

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
    ToonAreaParams toon,
    float3 diffuse)
{

    float litInput = max(halfLambert * shadowVisibility, toon.MinLight);

    float shadowFactor = smoothstep(
        toon.ShadowThreshold - toon.ShadowSmoothness,
        toon.ShadowThreshold + toon.ShadowSmoothness,
        litInput);

    float3 litColor = baseLit * diffuse;
    float3 shadowColor = baseLit * toon.ShadowColor.rgb;

    float3 toonColor = lerp(shadowColor, litColor, shadowFactor);
    toonColor += baseLit * Light.Ambient.rgb;

    return toonColor;
}

// FaceSDF_Angle.png は画素ごとに顔の水平方向の向きを持つ。0.5 が正面、0.25 が左の真横、0.75 が FaceSDFRight 側の真横、0 と 1 が真後ろ。
// 真横より外の値は鼻の脇など「光と反対側なら常に暗い」所。R は右からの光、G は左からの光で使う。作り方は tools/generate_face_sdf_angle.py。
// 標準の SDF と同じく、光が光の側から回り込む角度（0〜180°）と画素の境目の角度を比べる。片側だけの比較なので、
// 真後ろ寄りの向き（鼻影）が逆光で明るくならない。境目の角度は、身体の Half-Lambert が Body Toon の Threshold を
// 切る角度（光の pitch を含む）と同じにする。戻り値は境目で Threshold になり、境目付近の変化の速さも身体と同じ。
float ComputeFaceSDFLighting(float2 uv, float3 lightDirection)
{
    float2 sdfChannels = g_FaceSDFTexture.Sample(g_FaceSDFSampler, uv).rg;
    float lightRight = dot(lightDirection, FaceSDFRight.xyz);
    float lightForward = dot(lightDirection, FaceSDFForward.xyz);
    float horizontal = sqrt(lightRight * lightRight + lightForward * lightForward);
    bool isRightLight = lightRight >= 0.0f;
    float angle = ((isRightLight ? sdfChannels.r : sdfChannels.g) - 0.5f) * 6.28318531f;
    // 光の側へ向くほど正になる向き。
    float towardLight = isRightLight ? angle : -angle;
    float lightYaw = atan2(abs(lightRight), lightForward);
    float limit = acos(clamp((2.0f * BodyToon.ShadowThreshold - 1.0f) / max(horizontal, 1.0e-4f), -1.0f, 1.0f));
    float slope = max(0.5f * horizontal * sin(limit), 0.02f);
    return BodyToon.ShadowThreshold + (towardLight + limit - lightYaw) * slope;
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

// 境目と最低光量は身体の値を使い、顔と身体が同じ角度で暗くなるようにする。影の色と縁の硬さは顔の値。
float3 ApplyFaceSDF(float3 baseLit, float sdfLighting, float3 diffuse, float3 shadow)
{
    sdfLighting = max(sdfLighting, BodyToon.MinLight);
    float styleSmoothness = clamp(FaceToon.ShadowSmoothness, 0.0f, 0.001f);
    float pixelSmoothness = 0.5f * fwidth(sdfLighting);
    float smoothness = max(max(styleSmoothness, pixelSmoothness), 0.0001f);
    float shadowFactor = smoothstep(
        BodyToon.ShadowThreshold - smoothness,
        BodyToon.ShadowThreshold + smoothness,
        sdfLighting);
    float3 litColor = baseLit * diffuse;
    float3 shadowColor = baseLit * shadow;
    return lerp(shadowColor, litColor, shadowFactor) + baseLit * Light.Ambient.rgb;
}

// 太陽と月で同じ分色を使う。投影は太陽だけに適用する。
float3 ShadeLight(PixelInput input, float3 baseLit, float3 normal, float3 lightDirection, bool isMoon)
{
    float halfLambert = dot(normal, lightDirection) * 0.5f + 0.5f;
    float shadowVisibility = 1.0f;
    float faceVisibility = 1.0f;
    float3 diffuse = Light.Diffuse.rgb;
    ToonAreaParams body = BodyToon;
    ToonAreaParams face = FaceToon;
    if (isMoon)
    {
        diffuse = Light.MoonColor.rgb;
#if defined(TERRAIN_BLEND) || defined(BUILDING_ALPHA_CUTOUT)
        // 砂や壁の暖色を抑え、月明かりの色を出す。
        float luminance = dot(baseLit, float3(0.2126f, 0.7152f, 0.0722f));
        baseLit = lerp(luminance.xxx, baseLit, Light.MoonColor.w);
#endif
        body.ShadowColor.rgb = Light.NightShadow.rgb;
        face.ShadowColor.rgb = Light.NightShadow.rgb;
    }
    else
    {
        shadowVisibility = ComputeShadowVisibility(input.WorldPosition, normal);
        if (FaceSDFEnabled > 0.5f)
        {
            faceVisibility = ComputeFaceCastShadowVisibility(lightDirection);
        }
    }
    // 顔の肌は MAT_FaceSDF 材質で判定する。条件は描画単位で一定なので分岐で fwidth を使える。
    float3 toonColor;
    if (Material.FaceSDFEnable)
    {
        if (FaceSDFEnabled > 0.5f)
        {
            // 身体の Half-Lambert × 投影と同じく、閾値判定の前に投影の可視度を掛ける。
            float sdfLighting = ComputeFaceSDFLighting(input.FaceUv, lightDirection)
                * faceVisibility;
            toonColor = ApplyFaceSDF(baseLit, sdfLighting, diffuse, face.ShadowColor.rgb);
        }
        else
        {
            toonColor = ApplyToon(baseLit, halfLambert, shadowVisibility, face, diffuse);
        }
    }
    else
    {
        toonColor = ApplyToon(baseLit, halfLambert, shadowVisibility, body, diffuse);
        // 目など MAT_Body のうち遮罩で顔とされた所も、顔と同じ SDF と頭部一点の投影で陰影を付ける。
        // 遮罩は画素ごとに変わるため分岐せず両方を求めて混ぜ、ApplyFaceSDF の fwidth を有効に保つ。
        if (FaceSDFEnabled > 0.5f)
        {
            float faceMask = g_FaceMaskTexture.Sample(g_SamplerState, input.Uv).r;
            float sdfLighting = ComputeFaceSDFLighting(input.FaceUv, lightDirection)
                * faceVisibility;
            toonColor = lerp(toonColor, ApplyFaceSDF(baseLit, sdfLighting, diffuse, face.ShadowColor.rgb), faceMask);
        }
    }

    float3 color = toonColor + Material.Emissive.rgb;
#if defined(TERRAIN_BLEND)
    float slopeLight = smoothstep(TerrainSlopeShadeLow, TerrainSlopeShadeHigh, halfLambert);
    float3 tint = isMoon ? float3(1.0f, 1.0f, 1.0f) : TerrainSlopeShadeTint;
    color *= lerp((1.0f - TerrainSlopeShadeStrength) * tint, float3(1.0f, 1.0f, 1.0f), slopeLight);
#endif
    return color;
}

float4 main(in PixelInput input) : SV_Target
{
#if defined(PLATFORM_ATLAS)
    float4 baseColor = SamplePlatformAtlas(g_Texture, g_SamplerState, input.Uv, input.AtlasBounds);
#else
    float4 baseColor = Material.TextureEnable
        ? g_Texture.Sample(g_SamplerState, input.Uv)
        : float4(1.0f, 1.0f, 1.0f, 1.0f);
#endif

#if defined(BUILDING_ALPHA_CUTOUT)
    clip(baseColor.a - 0.5f);
    {
        float3 dustNormal = normalize(input.Normal);
#if defined(PLATFORM_ATLAS)
        float2 sideUv = float2(input.FaceUv.x / DustWidth, input.FaceUv.y / DustHeight);
#else
        // 建物の面は専用の座標を持たないため、ワールド座標で投影する。
        float2 sideUv = float2((input.WorldPosition.x + input.WorldPosition.z) / DustWidth, input.WorldPosition.y / DustHeight);
#endif
        // ここまでの y は下端からの高さ（画像一枚で 1）。画像より上は上半分を折り返し、根元の砂を繰り返さない。
        sideUv.y = (sideUv.y < 1.0f) ? 1.0f - sideUv.y : 0.5f - abs(frac(sideUv.y - 1.0f) - 0.5f);
        // 繰り返しサンプラーで上下の端が混ざらないよう内側へ寄せる。
        sideUv.y = clamp(sideUv.y, 0.01f, 0.99f);
        float4 side = DustSideTexture.Sample(g_SamplerState, sideUv);
        float4 top = DustTopTexture.Sample(g_SamplerState, input.WorldPosition.xz / DustWidth);
        side.a = side.a * DustSideStrength / 100.0f;
        top.a = top.a * DustTopStrength / 100.0f;
        float4 dust = lerp(side, top, smoothstep(0.55f, 0.85f, dustNormal.y));
        // 下を向く面には積もらせない。
        baseColor.rgb = lerp(baseColor.rgb, dust.rgb, dust.a * smoothstep(-0.7f, -0.35f, dustNormal.y));
    }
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
    // 足跡は形を変えず、高さの傾きで法線を曲げて陰影だけを付ける。範囲の端は薄めて切れ目を見せない。
    float2 footprintSlope = float2(0.0f, 0.0f);
    if (FootprintWindowSize > 0.0f)
    {
        float2 footprintUv = (input.WorldPosition.xz - FootprintOrigin) / FootprintWindowSize;
#if defined(FOOTPRINT_GIZMO)
        if (FootprintDebugCoverage > 0.0f)
        {
            // 地形に沿って更新範囲の内側に枠を描く。
            const float kBorderWidth = 0.22f;
            float2 distanceToSides = min(footprintUv, 1.0f - footprintUv) * FootprintWindowSize;
            float distanceToEdge = min(distanceToSides.x, distanceToSides.y);
            if (distanceToEdge >= 0.0f && distanceToEdge < kBorderWidth)
            {
                return float4(1.0f, 0.05f, 1.0f, 1.0f);
            }
        }
#endif
        float2 footprintEdge = abs(footprintUv - 0.5f) * 2.0f;
        float footprintFade = 1.0f - smoothstep(0.85f, 0.98f, max(footprintEdge.x, footprintEdge.y));
        if (footprintFade > 0.0f)
        {
            // 視差遮蔽：視線に沿って高さを下りながら探し、最初に地面へ入った位置の足跡を使う。
            // 斜めから見ると手前の縁が奥の底を隠し、凹みに奥行きが出る。地形の傾きは無視し、水平面として扱う。
            float3 toCamera = normalize(AlphaDitherCameraPosition.xyz - input.WorldPosition);
            // 遠くと、ほぼ真横からの視線では使わない（ずれが大きくなりすぎる）。
            float parallax = (1.0f - smoothstep(12.0f, 20.0f, cameraDistance)) * smoothstep(0.15f, 0.35f, toCamera.y);
            if (parallax > 0.0f)
            {
                // 高さ y の面と視線の交点は、元の点から shift * y だけ水平にずれる。
                float2 shift = toCamera.xz / max(toCamera.y, 0.15f) * parallax;
                float2 origin = input.WorldPosition.xz;
                const int kSteps = 16;
                float stepHeight = (FootprintRimHeight + FootprintDepth) / kSteps;
                float previousY = FootprintRimHeight;
                float previousH = FootprintHeight((origin + shift * previousY - FootprintOrigin) / FootprintWindowSize);
                float hitY = previousY;
                if (previousY > previousH)
                {
                    [loop]
                    for (int i = 1; i <= kSteps; ++i)
                    {
                        float y = FootprintRimHeight - stepHeight * i;
                        float h = FootprintHeight((origin + shift * y - FootprintOrigin) / FootprintWindowSize);
                        if (y <= h)
                        {
                            // 前後二点の間で、視線と高さの線が交わる所へ寄せる。
                            float above = previousY - previousH;
                            float below = h - y;
                            hitY = lerp(previousY, y, above / max(above + below, 1.0e-5f));
                            break;
                        }
                        previousY = y;
                        previousH = h;
                        hitY = y;
                    }
                }
                footprintUv = (origin + shift * hitY - FootprintOrigin) / FootprintWindowSize;
            }
            float texelUv = FootprintTexelSize / FootprintWindowSize;
            float dx = FootprintHeight(footprintUv + float2(texelUv, 0.0f)) - FootprintHeight(footprintUv - float2(texelUv, 0.0f));
            float dz = FootprintHeight(footprintUv + float2(0.0f, texelUv)) - FootprintHeight(footprintUv - float2(0.0f, texelUv));
            footprintSlope = float2(dx, dz) / (2.0f * FootprintTexelSize) * footprintFade;
            float footprintPit = FootprintTexture.SampleLevel(g_SamplerState, footprintUv, 0).r * footprintFade;
            baseColor.rgb *= 1.0f - footprintPit * FootprintDarken;
        }
    }
    if (TerrainVariationStrength > 0.0f)
    {
        // 低い所（谷）ほど LowTint、高い所（稜線）ほど HighTint。大きな雑音で同じ高さでも場所ごとに少し揺らす。
        float2 patchPosition = input.WorldPosition.xz * TerrainVariationScale;
        float patches = TerrainNoise(patchPosition) * 0.65f + TerrainNoise(patchPosition * 2.7f + 13.1f) * 0.35f;
        float height = smoothstep(TerrainVariationHeightLow, TerrainVariationHeightHigh, input.WorldPosition.y);
        float3 tint = lerp(TerrainVariationLowTint, TerrainVariationHighTint, saturate(height * 0.6f + patches * 0.4f));
        baseColor.rgb *= lerp(float3(1.0f, 1.0f, 1.0f), tint, TerrainVariationStrength);
    }
#endif

    if (OutlineDrawingEnabled > 0.5f)
    {
        float4 outlineColor = OutlineColor;
        // 頂点の alpha 0 は「外輪郭を出さない」の印。出す頂点との境目で補間された値を半透明とみなすと、線に点状の穴が空く。
        float outlineVisibility = (input.Color.a > 0.0001f) ? 1.0f : 0.0f;
        outlineColor.a *= baseColor.a * Material.Diffuse.a * outlineVisibility;
        outlineColor = ApplyInstanceOverride(outlineColor);
        // 完全透明な髪・衣服の texel は、外輪郭にも残さない。
        clip(outlineColor.a - 0.0001f);
        ApplyAlphaDither(input, outlineColor.a);
        return outlineColor;
    }

    float3 normal = normalize(input.Normal);
#if defined(TERRAIN_BLEND)
    normal = normalize(normal - float3(footprintSlope.x, 0.0f, footprintSlope.y));
#endif
    float3 baseLit = baseColor.rgb * Material.Diffuse.rgb;
    float night = Light.MoonDirection.w;
    float4 color = 0.0f;
    if (night < 1.0f)
    {
        color.rgb = ShadeLight(input, baseLit, normal, normalize(-Light.Direction.xyz), false) * (1.0f - night);
    }
    if (night > 0.0f)
    {
        color.rgb += ShadeLight(input, baseLit, normal, -Light.MoonDirection.xyz, true) * night;
    }
    if (BodyToon.IsTwoToneEnabled > 0.5f)
    {
        // タイトルでは材質色を使わず、法線による二色だけで形を示す。
        float halfLambert = dot(normal, normalize(-Light.Direction.xyz)) * 0.5f + 0.5f;
        color.rgb = lerp(BodyToon.ShadowColor.rgb, Light.Diffuse.rgb,
            step(BodyToon.ShadowThreshold, halfLambert));
    }
    color.a = baseColor.a * Material.Diffuse.a * input.Color.a;
    color = ApplyInstanceOverride(color);

    ApplyAlphaDither(input, color.a);
    // HDR 描画先へリニア値を書き、sRGB への変換は ToneMappingPS で行う。
    return color;
}

/// @endcond
