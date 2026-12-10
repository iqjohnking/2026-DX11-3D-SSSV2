#pragma once

#include "Graphics/Model/MeshBase.h"

#include <optional>

/// 底面の中心を原点とする台形断面。上面は Y = height に置く。
class RampMesh final : public MeshBase
{
public:
    /// 再生成時は既存データを消去する。不正な寸法では空のまま false を返す。
    /// topLength は底面以下、topPosition は 0～1 の範囲で指定する。
    bool Create(float width, float height, float bottomLength, float topLength, float topPosition,
                const std::optional<PlatformAtlasSettings>& atlas = {});
};
