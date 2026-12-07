/// @file
/// @brief 視点からの深さでカスケードを選び、PCF と境界の混合で影の可視率を求める。

/// @cond HLSL_IMPLEMENTATION
#ifndef SHADOW_SAMPLING_INCLUDED
#define SHADOW_SAMPLING_INCLUDED

// b1 は V2 の材質用。法線補正は b5 に配置する。
cbuffer ShadowNormalBiasBuffer : register(b5)
{
    float3 ShadowWorldTexelSizes;
    float ShadowNormalOffsetScale;
};

float3 OffsetShadowReceiver(float3 worldPosition, float3 normal, float3 directionToLight, int cascade)
{
    float angleScale = 1.0f - saturate(dot(normal, directionToLight));
    float distance = ShadowWorldTexelSizes[cascade] * ShadowNormalOffsetScale * angleScale;
    return worldPosition + normal * distance;
}

// V1 の三層 PCF、距離フェード、NdotL の厳密な閾値比較を維持する。
Texture2DArray ShadowMap : register(t3);
SamplerComparisonState ShadowSampler : register(s1);

cbuffer ShadowBuffer : register(b13)
{
    row_major float4x4 ShadowLightViewProjection[3];
    float4 ShadowSplitDepths;
    float4 ShadowCameraDepthPlane;
    float4 ShadowParameters;
    float4 ShadowCascadeParameters;
};

float SampleShadowCascade(float3 worldPosition, int cascade)
{
    float visibility = 1.0f;
    float4 lightClip = mul(float4(worldPosition, 1.0f), ShadowLightViewProjection[cascade]);
    if (lightClip.w > 0.0001f)
    {
        float3 lightNdc = lightClip.xyz / lightClip.w;
        float2 shadowUv = float2(lightNdc.x * 0.5f + 0.5f, -lightNdc.y * 0.5f + 0.5f);
        if (lightNdc.z >= 0.0f && lightNdc.z <= 1.0f &&
            all(shadowUv >= 0.0f) && all(shadowUv <= 1.0f))
        {
            float compareDepth = lightNdc.z - max(ShadowParameters.z, 0.0f);
            int pcfRadius = clamp((int)ShadowCascadeParameters.y, 0, 3);
            float visibleSamples = 0.0f;
            [loop]
            for (int y = -pcfRadius; y <= pcfRadius; ++y)
            {
                [loop]
                for (int x = -pcfRadius; x <= pcfRadius; ++x)
                {
                    float2 sampleOffset = float2(x, y) * ShadowParameters.xy;
                    float2 sampleUv = shadowUv + sampleOffset;
                    visibleSamples += ShadowMap.SampleCmpLevelZero(
                        ShadowSampler, float3(sampleUv, (float)cascade), compareDepth);
                }
            }
            float kernelWidth = (float)(2 * pcfRadius + 1);
            visibility = visibleSamples / (kernelWidth * kernelWidth);
        }
    }
    return visibility;
}

// カメラ深度から段を選び、隣の段と混合する。範囲外は遮蔽なし。
// 法線補正は normal と光源方向の角度で決まり、normal が光源方向なら補正しない。
float SampleCascadedShadow(float3 worldPosition, float3 normal, float3 directionToLight)
{
    float visibility = 1.0f;
    float cameraDepth = dot(float4(worldPosition, 1.0f), ShadowCameraDepthPlane);
    if (cameraDepth >= ShadowCascadeParameters.x && cameraDepth < ShadowSplitDepths.z)
    {
        int cascade = cameraDepth > ShadowSplitDepths.y ? 2 : (cameraDepth > ShadowSplitDepths.x ? 1 : 0);
        float nearDepth = ShadowCascadeParameters.x;
        if (cascade > 0)
        {
            nearDepth = ShadowSplitDepths[cascade - 1];
        }
        float farDepth = ShadowSplitDepths[cascade];
        float blendWidth = max((farDepth - nearDepth) * ShadowSplitDepths.w, 0.0001f);
        float blend = smoothstep(farDepth - blendWidth, farDepth, cameraDepth);
        float3 receiverPosition = OffsetShadowReceiver(worldPosition, normal, directionToLight, cascade);
        visibility = SampleShadowCascade(receiverPosition, cascade);
        [branch]
        if (blend > 0.0f)
        {

            float nextVisibility = 1.0f;
            [branch]
            if (cascade < 2)
            {
                float3 nextReceiverPosition = OffsetShadowReceiver(worldPosition, normal, directionToLight, cascade + 1);
                nextVisibility = SampleShadowCascade(nextReceiverPosition, cascade + 1);
            }
            visibility = lerp(visibility, nextVisibility, blend);
        }
    }
    return visibility;
}

float3 GetDirectionToShadowLight()
{
    return -Light.Direction.xyz * rsqrt(max(dot(Light.Direction.xyz, Light.Direction.xyz), 1.0e-8f));
}

float ComputeShadowVisibility(float3 worldPosition, float3 worldNormal)
{
    float visibility = 1.0f;
    float shadowStrength = saturate(ShadowParameters.w);
    if (shadowStrength > 0.0f)
    {
        float3 normal = worldNormal * rsqrt(max(dot(worldNormal, worldNormal), 1.0e-8f));
        float3 directionToLight = GetDirectionToShadowLight();

        if (clamp(dot(normal, directionToLight), -1.0f, 1.0f) < ShadowCascadeParameters.z)
        {
            visibility = 0.0f;
        }
        else
        {
            visibility = SampleCascadedShadow(worldPosition, normal, directionToLight);
        }
    }
    return lerp(1.0f, visibility, shadowStrength);
}

// 面の向きを持たない一点が、他の物体の投影に入っているかだけを調べる。
// NdotL による強制陰影と法線補正は使わない。
float ComputePointShadowVisibility(float3 worldPosition)
{
    float visibility = 1.0f;
    float shadowStrength = saturate(ShadowParameters.w);
    if (shadowStrength > 0.0f)
    {
        float3 directionToLight = GetDirectionToShadowLight();
        visibility = SampleCascadedShadow(worldPosition, directionToLight, directionToLight);
    }
    return lerp(1.0f, visibility, shadowStrength);
}

#endif

/// @endcond
