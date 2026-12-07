/// @file
/// @brief アトラスの指定領域を繰り返す。領域の境界に揃う mip と内側のサンプルで隣接領域の混入を防ぐ。

/// @cond HLSL_IMPLEMENTATION
// 選択範囲の全辺がテクセル境界に揃う mip だけを使う。
// 各 mip の半テクセル分だけ内側で補間し、隣のマスの色や透明度を混ぜない。
float4 SamplePlatformAtlas(Texture2D atlas, SamplerState atlasSampler, float2 repeatUv, float4 bounds)
{
    uint width, height;
    atlas.GetDimensions(width, height);
    float2 size = float2(width, height);
    uint4 edges = uint4(round(bounds * size.xyxy));
    uint maxMip = firstbitlow(edges.x | edges.y | edges.z | edges.w);
    float2 span = bounds.zw - bounds.xy;
    // frac で座標が折り返す前に mip を決め、繰り返しの境目で急にぼかさない。
    float lod = clamp(atlas.CalculateLevelOfDetail(atlasSampler, repeatUv * span), 0.0f, float(maxMip));
    float2 uv = bounds.xy + frac(repeatUv) * span;
    float low = floor(lod);
    float high = ceil(lod);
    float2 lowInset = 0.5f * exp2(low) / size;
    float2 highInset = 0.5f * exp2(high) / size;
    float4 lowColor = atlas.SampleLevel(atlasSampler, clamp(uv, bounds.xy + lowInset, bounds.zw - lowInset), low);
    float4 highColor = atlas.SampleLevel(atlasSampler, clamp(uv, bounds.xy + highInset, bounds.zw - highInset), high);
    return lerp(lowColor, highColor, lod - low);
}

/// @endcond
