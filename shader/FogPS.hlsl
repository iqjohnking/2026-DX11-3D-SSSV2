/// @file
/// @brief 不透明物の距離霧と、空にもかかる低空の砂塵を合成する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D SceneTexture : register(t0);
Texture2D<float> DepthTexture : register(t1);

cbuffer FogBuffer : register(b10)
{
    row_major float4x4 InverseViewProjection;
    float3 CameraPosition;
    float DistanceStart;
    float3 BackgroundColor;
    float DistanceEnd;
    float3 HeightFogColor;
    float DistanceStrength;
    float Density;
    float HeightFalloff;
    float StartDistance;
    float MaxOpacity;
    float SkyDistance;
    float DustNoiseStrength;
    float DustNoiseScale;
    float DustNoiseStretch;
    float2 WindDirection;
    float NoisePhase;
    float NoisePeriod;
    float3 DustNoiseColor;
    float DustNoiseStartDistance;
};

float CalculateDistanceFog(float rayLength)
{
    return smoothstep(DistanceStart, DistanceEnd, rayLength) * DistanceStrength;
}

// y = 0 より下は地表と同じ密度。上側だけ指数分布を積分する。
float CalculateHeightFogOpticalDepth(float startY, float endY, float fogLength)
{
    float low = min(startY, endY);
    float high = max(startY, endY);
    float average = 1.0f;
    if (high > 0.0f)
    {
        float above = high / (high - min(low, 0.0f));
        float baseY = max(low, 0.0f);
        float x = HeightFalloff * (high - baseY);
        // 低い側から積分して指数を非正に保つ。水平に近いときは一次近似で桁落ちを避ける。
        float mean = x < 1.0e-3f ? 1.0f - 0.5f * x : (1.0f - exp(-x)) / x;
        float meanAbove = exp(-HeightFalloff * baseY) * mean;
        average = lerp(1.0f, meanAbove, above);
    }
    return Density * fogLength * average;
}

float DustHash(float2 cell)
{
    cell -= NoisePeriod * floor(cell / NoisePeriod);
    return frac(sin(dot(cell, float2(127.1f, 311.7f))) * 43758.5453f);
}

float ValueNoise(float2 position)
{
    float2 cell = floor(position);
    float2 local = frac(position);
    float2 weight = local * local * (3.0f - 2.0f * local);
    float a = lerp(DustHash(cell), DustHash(cell + float2(1.0f, 0.0f)), weight.x);
    float b = lerp(DustHash(cell + float2(0.0f, 1.0f)), DustHash(cell + 1.0f), weight.x);
    return lerp(a, b, weight.y);
}

// 視線の終点を風向きの格子に投影し、移動する密度のむらを一度だけ評価する。
float SampleDustNoise(float2 worldXZ, bool hasSurfaceDust)
{
    float2 across = float2(-WindDirection.y, WindDirection.x);
    float2 p = float2(dot(worldXZ, WindDirection), dot(worldXZ, across) * DustNoiseStretch) * DustNoiseScale;
    p.x -= NoisePhase;

    // 画素より細かい模様は平均値に戻す。遠景や深度の境界では高周波から消える。
    float footprint = max(length(ddx(p)), length(ddy(p)));
    float opacity = 0.0f;
    [branch]
    if (hasSurfaceDust && footprint < 1.0f)
    {
        float2 weight = 1.0f - smoothstep(0.5f, 1.0f, footprint * float2(1.0f, 2.0f));
        float coarse = ValueNoise(p) * 2.0f - 1.0f;
        float fine = ValueNoise(p * 2.0f + 7.0f) * 2.0f - 1.0f;
        // 正の部分だけに色を付け、模様の隙間や細部の消えた遠景に一様な霧を残さない。
        float pattern = 0.65f * weight.x * coarse + 0.35f * weight.y * fine;
        opacity = DustNoiseStrength * saturate(pattern);
    }
    return opacity;
}

float3 CompositeFog(float3 scene, float distanceFog, float heightFog, float dustNoise)
{
    float visibility = 1.0f - distanceFog;
    float3 atmosphere = scene * (visibility * (1.0f - heightFog))
        + HeightFogColor * (visibility * heightFog) + BackgroundColor * distanceFog;
    // 手前を流れる模様は二つの霧の濃さに左右されない。
    return lerp(atmosphere, DustNoiseColor, dustNoise);
}

float4 main(float4 position : SV_Position) : SV_Target
{
    int3 pixel = int3(position.xy, 0);
    float4 color = SceneTexture.Load(pixel);
    float depth = DepthTexture.Load(pixel);
    bool isSky = depth >= 1.0f;
    float width, height;
    DepthTexture.GetDimensions(width, height);
    float2 uv = position.xy / float2(width, height);
    float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), InverseViewProjection);
    float3 surface = world.xyz / world.w;
    float3 ray = surface - CameraPosition;
    float distanceToCamera = length(ray);
    float distanceFog = isSky ? 0.0f : CalculateDistanceFog(distanceToCamera);

    float heightFog = 0.0f;
    if (Density > 0.0f && MaxOpacity > 0.0f)
    {
        float rayLength = isSky ? SkyDistance : distanceToCamera;
        float directionY = ray.y / max(distanceToCamera, 1.0e-5f);
        float startY = CameraPosition.y + directionY * StartDistance;
        float endY = CameraPosition.y + directionY * rayLength;
        float opticalDepth = CalculateHeightFogOpticalDepth(startY, endY, max(rayLength - StartDistance, 0.0f));
        heightFog = MaxOpacity * (1.0f - exp(-opticalDepth));
    }

    float dustNoise = 0.0f;
    if (DustNoiseStrength > 0.0f)
    {
        // 微分を使うので、空や近景の判定は関数内で行う。
        bool hasSurfaceDust = !isSky && distanceToCamera > DustNoiseStartDistance;
        float opacity = SampleDustNoise(surface.xz, hasSurfaceDust);
        float fadeLength = max(DustNoiseStartDistance, 1.0e-5f);
        dustNoise = opacity * saturate((distanceToCamera - DustNoiseStartDistance) / fadeLength);
    }
    color.rgb = CompositeFog(color.rgb, distanceFog, heightFog, dustNoise);
    return color;
}

/// @endcond
