// V1 の SU_VS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"

PixelInput main(in VertexInput input)
{
    PixelInput output;

    float4 localPos = float4(input.Position, 1.0f);
    float4 worldPos = mul(localPos, World);
    float4 viewPos = mul(worldPos, View);
    float4 clipPos = mul(viewPos, Projection);

    output.Position = clipPos;
    output.ClipPosition = clipPos;
    output.WorldPosition = worldPos.xyz;
    float3x3 world3x3 = (float3x3)World;
    float3 axisLengthSq = float3(
        max(dot(world3x3[0], world3x3[0]), 1.0e-6f),
        max(dot(world3x3[1], world3x3[1]), 1.0e-6f),
        max(dot(world3x3[2], world3x3[2]), 1.0e-6f));
    output.Normal = normalize(mul(input.Normal / axisLengthSq, world3x3));
    output.Tangent = normalize(mul(input.Tangent / axisLengthSq, world3x3));
    output.Color = input.Color;
    output.Uv = input.Uv;
    output.FaceUv = input.Uv;

    return output;
}
