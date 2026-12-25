#pragma once

/// HLSL の register 番号と対応する。スロットを変更する場合はシェーダー側も変更する。
namespace ShaderSlots
{
inline constexpr unsigned int WorldViewProjection = 0; // VS: b0
inline constexpr unsigned int Material = 1;            // PS: b1
inline constexpr unsigned int InstanceOverride = 3;   // PS: b3
inline constexpr unsigned int Bones = 2;               // VS: b2
    inline constexpr unsigned int kNormalDebug = 3;    // GS: b3
inline constexpr unsigned int DiffuseTexture = 0;      // PS: t0
inline constexpr unsigned int DefaultSampler = 0;      // PS: s0
inline constexpr unsigned int FaceSDF = 2;             // PS: b2
inline constexpr unsigned int Light = 4;               // PS: b4
inline constexpr unsigned int AlphaDither = 7;         // PS: b7
inline constexpr unsigned int Toon = 8;                // PS: b8
    inline constexpr unsigned int kOutline = 9;        // VS・PS: b9
inline constexpr unsigned int DitherTexture = 1;       // PS: t1
inline constexpr unsigned int FaceSDFTexture = 4;      // PS: t4
inline constexpr unsigned int FaceSDFSampler = 2;      // PS: s2
    inline constexpr unsigned int kFaceMaskTexture = 7; // VS・PS: t7
    inline constexpr unsigned int kShadowNormalBias = 5; // PS: b5
    inline constexpr unsigned int kBulletStyles = 6;     // PS: b6
    inline constexpr unsigned int kBulletInstances = 0;  // VS: t0
    inline constexpr unsigned int kShadow = 13;          // PS: b13
    inline constexpr unsigned int kShadowMap = 3;        // PS: t3
    inline constexpr unsigned int kShadowSampler = 1;    // PS: s1
    inline constexpr unsigned int kPostProcess = 10;     // PS: b10
    inline constexpr unsigned int kPostProcessInput = 0; // PS: t0
    inline constexpr unsigned int kParticleDraw = 11;    // VS・PS: b11
    inline constexpr unsigned int kTerrainBlendTexture = 5; // PS: t5
    inline constexpr unsigned int kDustSideTexture = 8;     // PS: t8
    inline constexpr unsigned int kDustTopTexture = 9;      // PS: t9
    inline constexpr unsigned int kTerrainBlend = 10;      // PS: b10
    inline constexpr unsigned int kBuildingDust = 10;      // PS: b10（地面の重ね貼りとは同じ描画で使わない）
    inline constexpr unsigned int kParticleDepth = 5;    // PS: t5
    inline constexpr unsigned int kSceneColor = 8;      // PS: t8
    inline constexpr unsigned int kRefractionDepth = 9; // PS: t9
    inline constexpr unsigned int kTrailRefraction = 0;  // PS: b0
    inline constexpr unsigned int kFootprintMap = 6;     // PS: t6
    inline constexpr unsigned int kFootprint = 12;       // PS: b12
    inline constexpr unsigned int kMinimap = 10;         // PS: b10（後処理や地面の重ね貼りとは同じ描画で使わない）
    inline constexpr unsigned int kMinimapTexture = 1;   // PS: t1
}
