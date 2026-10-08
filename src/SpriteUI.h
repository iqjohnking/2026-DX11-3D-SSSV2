#pragma once

#include "SpriteBase.h"

// 左上原点、右が +X、下が +Y。Size と Position は現在の画面のピクセル単位。
class SpriteUI final : public SpriteBase
{
public:
    RenderLayer GetRenderLayer() const override { return RenderLayer::UI; }
    // Transform の X・Y 位置、X・Y 拡大率、Z 回転（ラジアン）を使用する。
    void Draw() override;
};
