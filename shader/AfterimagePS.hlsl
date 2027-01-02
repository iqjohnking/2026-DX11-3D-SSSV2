/// @file
/// @brief ジャスト回避の残像を設定色で描く。不透明度は描画インスタンスの Tint.a から受け取る。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// ジャスト回避の残像。面を設定色の単色（簡易の陰影つき）で半透明に描き、外輪郭は設定色で描く。
// 不透明度は InstanceOverride の Tint.a。見た目はここだけを差し替えて調整する。
#include "common.hlsl"
#include "InstanceOverride.hlsli"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PixelInput input) : SV_Target
{
    float4 baseColor = Material.TextureEnable ? g_Texture.Sample(g_SamplerState, input.Uv) : float4(1.0f, 1.0f, 1.0f, 1.0f);
    float alpha = baseColor.a * Material.Diffuse.a * input.Color.a * InstanceTint.a;
    // 透明な髪・衣服の texel は本体にも外輪郭にも残さない。
    clip(alpha - 0.01f);

    if (OutlineDrawingEnabled > 0.5f)
    {
        return float4(OutlineColor.rgb, OutlineColor.a * alpha);
    }

    float3 normal = normalize(input.Normal);
    float halfLambert = dot(normal, normalize(-Light.Direction.xyz)) * 0.5f + 0.5f;
    float moonLambert = dot(normal, -Light.MoonDirection.xyz) * 0.5f + 0.5f;
    float3 diffuse = lerp(Light.Diffuse.rgb * halfLambert, Light.MoonColor.rgb * moonLambert, Light.MoonDirection.w);
    // 貼圖の色は使わず、Tint.rgb の単色で塗る（透明部分の判定だけ貼圖を使う）。
    float3 baseLit = InstanceTint.rgb;
    return float4(baseLit * (diffuse + Light.Ambient.rgb) + Material.Emissive.rgb, alpha);
}

/// @endcond
