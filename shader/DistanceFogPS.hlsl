Texture2D SceneTexture : register(t0);
Texture2D<float> DepthTexture : register(t1);

cbuffer DistanceFogBuffer : register(b10)
{
    row_major float4x4 InverseViewProjection;
    float3 CameraPosition;
    float FogStart;
    float3 FogColor;
    float FogEnd;
    float FogStrength;
    float3 Padding;
};

// 不透明物の深度から鏡頭までの距離を求め、背景色へ混ぜる。何も描かれていない空（深度 1）は変えない。
float4 main(float4 position : SV_Position) : SV_Target
{
    int3 pixel = int3(position.xy, 0);
    float4 color = SceneTexture.Load(pixel);
    float depth = DepthTexture.Load(pixel);
    if (depth >= 1.0f)
    {
        return color;
    }
    float width, height;
    DepthTexture.GetDimensions(width, height);
    float2 uv = position.xy / float2(width, height);
    float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), InverseViewProjection);
    float distanceToCamera = distance(world.xyz / world.w, CameraPosition);
    float fog = smoothstep(FogStart, FogEnd, distanceToCamera) * FogStrength;
    color.rgb = lerp(color.rgb, FogColor, fog);
    return color;
}
