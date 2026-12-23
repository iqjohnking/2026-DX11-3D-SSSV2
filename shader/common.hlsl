/// @file
/// @brief モデル描画の入出力、材質、光源、骨行列の GPU レイアウトを共有する。

/// @cond HLSL_IMPLEMENTATION
#ifndef TOON_COMMON_INCLUDED
#define TOON_COMMON_INCLUDED

#include "SkinningConstants.hlsli"

// V1 common.hlsl の入出力と材質。V2 の row_major 行列と GPU slot に合わせる。
struct VertexInput
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
#if defined(PLATFORM_ATLAS)
    float2 OppositeUv : TEXCOORD1;
#endif
};

struct SkinnedVertexInput
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
    float2 FaceUv : TEXCOORD1;
    uint4 BoneIndices : BLENDINDICES;
    float4 BoneWeights : BLENDWEIGHT;
};

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float3 WorldPosition : TEXCOORD1;
    float4 ClipPosition : TEXCOORD2;
    float2 FaceUv : TEXCOORD3;
#if defined(PLATFORM_ATLAS)
    nointerpolation float4 AtlasBounds : TEXCOORD4;
#endif
};

struct DirectionalLightData
{
    float4 Ambient;
    float4 Diffuse;
    float4 Direction;
    float4 MoonDirection;
    float4 MoonColor;
    float4 NightShadow;
};

cbuffer WVP : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};

cbuffer LightBuffer : register(b4)
{
    DirectionalLightData Light;
}

struct MaterialParameters
{
    float4 Ambient;
    float4 Diffuse;
    float4 Specular;
    float4 Emissive;
    float Shininess;
    bool TextureEnable;
    bool FaceSDFEnable;
    bool Dummy;
};

cbuffer MaterialBuffer : register(b1)
{
    MaterialParameters Material;
}

cbuffer BoneBuffer : register(b2)
{
    row_major float4x4 BoneMatrices[SKINNING_MAX_BONES];
};

#include "ShadowSampling.hlsli"
#include "Outline.hlsli"

#endif

/// @endcond
