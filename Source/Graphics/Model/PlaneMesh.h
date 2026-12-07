#pragma once

#include "Graphics/Model/MeshBase.h"

/// XZ 平面上の矩形。原点を中心とし、表面は +Y を向く。
class PlaneMesh final : public MeshBase
{
public:
    /// 再生成時は既存データを消去する。不正な寸法では空のまま false を返す。
    bool Create(float width, float depth);
};
