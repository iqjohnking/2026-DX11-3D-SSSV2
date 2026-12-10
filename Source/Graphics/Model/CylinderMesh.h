#pragma once

#include "Graphics/Model/MeshBase.h"

#include <optional>

/// 原点を中心とする直立円柱。側面と上下のふたを生成する。
class CylinderMesh final : public MeshBase
{
public:
    /// 既存データを消してから作る。半径と高さは有限の正の値、分割数は 3 以上が必要。無効なら空のまま false。
    bool Create(float radius, float height, unsigned int segments = 32,
                const std::optional<PlatformAtlasSettings>& atlas = {});
};
