/// @file
/// @brief 板の中に球面を作り、流れる模様と擬似照明をリニア HDR 色で描く。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// 四角形の中に半球の法線を作り、球として塗る。場面の光源は使わず、HDR 描画先へリニア値を書く。
// 色は 中心→輪郭の Fresnel、内部を流れる模様、擬似光源の陰影と高光 を重ねる。
#include "BulletOrb.hlsli"

// 0～1 の擬似乱数。格子点ごとに同じ値を返す。
float Hash(float3 position)
{
    position = frac(position * 0.1031f);
    position += dot(position, position.zyx + 31.32f);
    return frac((position.x + position.y) * position.z);
}

// 格子点の乱数を滑らかに補間した 3D の値ノイズ。0～1。
float ValueNoise(float3 position)
{
    float3 cell = floor(position);
    float3 local = frac(position);
    float3 weight = local * local * (3.0f - 2.0f * local);
    float x00 = lerp(Hash(cell), Hash(cell + float3(1.0f, 0.0f, 0.0f)), weight.x);
    float x10 = lerp(Hash(cell + float3(0.0f, 1.0f, 0.0f)), Hash(cell + float3(1.0f, 1.0f, 0.0f)), weight.x);
    float x01 = lerp(Hash(cell + float3(0.0f, 0.0f, 1.0f)), Hash(cell + float3(1.0f, 0.0f, 1.0f)), weight.x);
    float x11 = lerp(Hash(cell + float3(0.0f, 1.0f, 1.0f)), Hash(cell + float3(1.0f, 1.0f, 1.0f)), weight.x);
    return lerp(lerp(x00, x10, weight.y), lerp(x01, x11, weight.y), weight.z);
}

// 細かさの違う 3 層を重ねる。0～1。
float FractalNoise(float3 position)
{
    float sum = 0.0f;
    float amplitude = 0.5f;
    [unroll]
    for (int octave = 0; octave < 3; ++octave)
    {
        sum += ValueNoise(position) * amplitude;
        position = position * 2.03f + 17.1f;
        amplitude *= 0.5f;
    }
    return sum / 0.875f;
}

// 球面の位置から模様を求める。一度ノイズで座標を歪めてから引き直し、渦を巻くように流す。
float FlowNoise(float3 normal, BulletStyle style, float time)
{
    float3 position = normal * style.NoiseScale;
    float flow = time * style.NoiseSpeed;
    float warp = FractalNoise(position + float3(flow, 0.0f, -flow * 0.7f));
    return FractalNoise(position + warp * 1.5f + float3(0.0f, -flow, flow * 0.37f));
}

float4 main(BulletPixelInput input) : SV_TARGET
{
    // 円の外は描かない。
    float radiusSquared = dot(input.Corner, input.Corner);
    if (radiusSquared > 1.0f)
    {
        discard;
    }
    BulletStyle style = BulletStyles[min(input.StyleIndex, BULLET_MAX_STYLES - 1)];

    // 鏡頭空間の半球として法線を作る。z は鏡頭側なので、そのまま N・V になる。
    float3 normal = float3(input.Corner, sqrt(saturate(1.0f - radiusSquared)));
    float fresnel = pow(saturate(1.0f - normal.z), style.RimPower);

    // 擬似光源の陰影。光の当たらない側を暗くして球の丸みを出す。
    float3 lightDirection = style.HighlightDirection.xyz;
    float halfLambert = saturate(dot(normal, lightDirection)) * 0.5f + 0.5f;
    float shade = lerp(1.0f, halfLambert, style.Shading);

    // 内部の模様は輪郭へ近づくほど薄くし、縁の発光を邪魔しない。
    float pattern = pow(FlowNoise(normal, style, input.AnimationTime), style.NoiseContrast);
    float3 interior = (style.CoreColor.rgb + style.NoiseColor.rgb * pattern) * shade;
    float3 color = lerp(interior, style.RimColor.rgb, fresnel);

    // 高光は鏡頭方向と擬似光源の中間方向で求める。
    float3 halfDirection = normalize(lightDirection + float3(0.0f, 0.0f, 1.0f));
    color += style.HighlightColor.rgb * pow(saturate(dot(normal, halfDirection)), style.HighlightPower);

    // Alpha・Additive では中心を透かし、輪郭ほど不透明にする。Opaque では無視される。
    float alpha = lerp(style.Opacity, 1.0f, fresnel);
    return float4(color * input.Intensity, alpha);
}

/// @endcond
