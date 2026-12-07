/// @file
/// @brief 頂点バッファを使わず、弾のインスタンスと頂点番号からカメラ向きの板を作る。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// 弾ごとに鏡頭へ向く四角形を GPU で展開する。頂点バッファは使わず、SV_VertexID と SV_InstanceID だけで組み立てる。
#include "common.hlsl"
#include "BulletOrb.hlsli"

StructuredBuffer<BulletInstance> BulletInstances : register(t0);

// 二つの三角形で四角形を作る。
static const float2 kCorners[6] =
{
    float2(-1.0f, -1.0f), float2(-1.0f, 1.0f), float2(1.0f, 1.0f),
    float2(-1.0f, -1.0f), float2(1.0f, 1.0f), float2(1.0f, -1.0f)
};

BulletPixelInput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    BulletInstance bullet = BulletInstances[instanceId];
    float2 corner = kCorners[vertexId];
    // row_major の View は列が鏡頭の軸になる。
    float3 right = float3(View[0][0], View[1][0], View[2][0]);
    float3 up = float3(View[0][1], View[1][1], View[2][1]);
    float3 worldPosition = bullet.Position + (right * corner.x + up * corner.y) * bullet.Radius;

    BulletPixelInput output = (BulletPixelInput)0;
    output.Position = mul(mul(float4(worldPosition, 1.0f), View), Projection);
    output.Corner = corner;
    output.StyleIndex = bullet.StyleIndex;
    output.Intensity = bullet.Intensity;
    output.AnimationTime = bullet.AnimationTime;
    return output;
}

/// @endcond
