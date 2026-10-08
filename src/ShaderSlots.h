#pragma once

// HLSL の register 番号と対応する。スロットを変更する場合はシェーダー側も変更する。
namespace ShaderSlots
{
inline constexpr unsigned int WorldViewProjection = 0; // VS: b0
inline constexpr unsigned int Material = 1;            // PS: b1
inline constexpr unsigned int DiffuseTexture = 0;      // PS: t0
inline constexpr unsigned int DefaultSampler = 0;      // PS: s0
}
