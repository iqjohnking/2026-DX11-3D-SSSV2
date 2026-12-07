#pragma once

#include "Graphics/Model/MeshBase.h"
#include "Graphics/Model/PlatformAtlasSettings.h"

#include <optional>

/// 原点を中心とする箱。各面を分離し、平らな法線と UV を持たせる。
class BoxMesh final : public MeshBase
{
public:
    /// 再生成時は既存データを消去する。不正な寸法では空のまま false を返す。
    bool Create(float width, float height, float depth, const std::optional<PlatformAtlasSettings>& atlas = {});
};
