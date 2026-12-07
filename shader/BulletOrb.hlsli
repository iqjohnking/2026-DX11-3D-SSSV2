/// @file
/// @brief インスタンスの位置・大きさと、種類ごとの外見を弾の VS・PS で共有する。

/// @cond HLSL_IMPLEMENTATION
#ifndef BULLET_ORB_HLSLI
#define BULLET_ORB_HLSLI

#include "BulletConstants.hlsli"

// C++ の BulletInstanceData と同じ 32 バイト。VS の t0 から読む。
struct BulletInstance
{
    float3 Position;
    float Radius;
    uint StyleIndex;
    float Intensity;
    // 模様の流れに使う秒数。弾ごとにずらして、同じ模様が並ばないようにする。
    float AnimationTime;
    float Padding;
};

// C++ の BulletStyleConstants と同じ 112 バイト。
struct BulletStyle
{
    float4 CoreColor;
    float4 RimColor;
    float4 NoiseColor;
    float4 HighlightColor;
    // xyz: 正規化した擬似光源の方向。x は画面の右、y は上、z は鏡頭側。
    float4 HighlightDirection;
    float RimPower;
    float Opacity;
    float NoiseScale;
    float NoiseSpeed;
    float NoiseContrast;
    float HighlightPower;
    float Shading;
    float Padding;
};

cbuffer BulletStyleBuffer : register(b6)
{
    BulletStyle BulletStyles[BULLET_MAX_STYLES];
};

struct BulletPixelInput
{
    float4 Position : SV_POSITION;
    // 四角形の中の位置。-1～1 で、x は画面の右、y は上。
    float2 Corner : TEXCOORD0;
    nointerpolation uint StyleIndex : TEXCOORD1;
    nointerpolation float Intensity : TEXCOORD2;
    nointerpolation float AnimationTime : TEXCOORD3;
};

#endif

/// @endcond
