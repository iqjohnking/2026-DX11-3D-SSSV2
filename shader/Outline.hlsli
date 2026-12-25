/// @file
/// @brief CPU と共有する輪郭設定を使い、輪郭描画の頂点をワールド法線に沿って広げる。

/// @cond HLSL_IMPLEMENTATION
#ifndef MODEL_OUTLINE_INCLUDED
#define MODEL_OUTLINE_INCLUDED

// Renderer::OutlineBufferData と同じ 48 バイト。VS と PS は同じ b9 を読む。
cbuffer OutlineBuffer : register(b9)
{
    float4 OutlineColor;
    float OutlineNearDistance;
    float OutlineFarDistance;
    float OutlineNearExpansion;
    float OutlineFarExpansion;
    float OutlineDrawingEnabled;
    // 顔の輪郭（あごの線）の幅の倍率。1 で身体と同じ幅。
    float OutlineFaceScale;
    float2 OutlinePadding;
};

float ComputeOutlineExpansion()
{
    // メッシュや頂点ごとではなく、物件の原点から一つの距離を求める。
    float4 objectWorldPosition = mul(float4(0.0f, 0.0f, 0.0f, 1.0f), World);
    float3 objectViewPosition = mul(objectWorldPosition, View).xyz;
    float distanceToCamera = length(objectViewPosition);
    float distanceRange = OutlineFarDistance - OutlineNearDistance;
    float distanceFactor = distanceRange > 0.0001f
        ? saturate((distanceToCamera - OutlineNearDistance) / distanceRange)
        : step(OutlineNearDistance, distanceToCamera);
    return lerp(OutlineNearExpansion, OutlineFarExpansion, distanceFactor);
}

float3 ComputeOutlinedWorldPosition(float3 worldPosition, float3 worldNormal, float expansion)
{
    float3 result = worldPosition;
    float normalLengthSquared = dot(worldNormal, worldNormal);
    if (expansion > 0.0f && normalLengthSquared > 1.0e-8f)
    {
        // 骨変形と非等方スケールの補正が済んだ表面法線を使う。
        result = worldPosition
            + worldNormal * rsqrt(normalLengthSquared) * expansion;
    }
    return result;
}

#endif

/// @endcond
