/// @file
/// @brief 共通 Toon シェーダーを、建物のアルファ抜きが有効な構成で使う。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#define BUILDING_ALPHA_CUTOUT
#include "SU_Toon_AlphaDitherPS.hlsl"

/// @endcond
