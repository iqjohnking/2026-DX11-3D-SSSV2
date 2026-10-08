#pragma once

#include "SpriteBase.h"

// カメラの位置へ正面を向ける画像。Size と Position はワールド単位。
class SpriteBillboard final : public SpriteBase
{
public:
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }
    // 向きはカメラから計算し、Transform の Z 回転だけを画像のロールに使用する。
    void Draw() override;
};
