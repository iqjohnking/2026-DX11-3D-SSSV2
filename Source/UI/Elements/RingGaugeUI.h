#pragma once

#include <string>

#include "UI/Elements/SpriteUI.h"

/// 真上から時計回りに満ちる輪。割合を画素ごとの角度と比べるため、大きさや割合が変わっても描画は一度で済む。
class RingGaugeUI final
{
public:
    bool Initialize(std::string& error);
    /// center と radius、thickness は画面のピクセル単位。radius は輪の外周で、thickness は外周から内側への太さ。
    /// fillRatio は 0～1。color の RGB はリニア値。
    void Draw(const DirectX::SimpleMath::Vector2& center, float radius, float thickness, float fillRatio,
        const DirectX::SimpleMath::Color& color);

private:
    SpriteUI m_Ring;
};
