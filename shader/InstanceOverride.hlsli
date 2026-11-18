// InstanceOverride と同じ 32 バイト。既定材質を変更せず、各描画の外観だけを変える。
cbuffer InstanceOverrideBuffer : register(b3)
{
    float4 InstanceTint;
    float4 InstanceFlash;
};
float4 ApplyInstanceOverride(float4 color)
{
    color *= InstanceTint;
    // 閃光は置き換えず加算し、元の模様と陰影を残す。
    color.rgb += InstanceFlash.rgb * saturate(InstanceFlash.a);
    return color;
}
