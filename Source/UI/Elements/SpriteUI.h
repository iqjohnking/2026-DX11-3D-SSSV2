#pragma once

#include "Object/Sprite/SpriteBase.h"

/// 左上原点、右が +X、下が +Y。Size と Position は現在の画面のピクセル単位。
class SpriteUI final : public SpriteBase
{
public:
    RenderLayer GetRenderLayer() const override { return RenderLayer::UI; }
    void UpdateFrame(float gameDeltaTime, float realDeltaTime) override
    { (void)gameDeltaTime; SpriteBase::Update(realDeltaTime); }
    /// Transform の X・Y 位置、X・Y 拡大率、Z 回転（ラジアン）を使用する。
    void Draw() override;
};
