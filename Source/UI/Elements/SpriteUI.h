#pragma once

#include "Graphics/Sprites/Sprite.h"

/// 画面に置く一枚の画像。左上原点、右が +X、下が +Y。大きさと位置は現在の画面のピクセル単位。
/// 世界の物体ではないので、持ち主が自分の描く順番で Draw を呼ぶ。
class SpriteUI final : public Sprite
{
public:
    void SetPosition(const DirectX::SimpleMath::Vector2& position) { m_Position = position; }
    /// ピボットを中心に回す角度（ラジアン）。
    void SetRotation(float radians) { m_Rotation = radians; }
    /// 縦横比を保って画面に収め、中央に置く。ピボットは左上に設定しておく。
    bool FitToViewport(float width, float height, float aspectRatio);
    void Draw();

private:
    DirectX::SimpleMath::Vector2 m_Position{0.0f, 0.0f};
    float m_Rotation = 0.0f;
};
