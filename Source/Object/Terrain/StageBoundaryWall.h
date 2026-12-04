#pragma once

#include "Object/ObjectBase.h"

struct StageBoundarySettings;

// 関卡の範囲の四辺に置く、見えない壁。地形の Collider だけを持ち、描画・影・カメラの避障には関わらない。
class StageBoundaryWall final : public ObjectBase
{
public:
    explicit StageBoundaryWall(const StageBoundarySettings& boundary);
};
