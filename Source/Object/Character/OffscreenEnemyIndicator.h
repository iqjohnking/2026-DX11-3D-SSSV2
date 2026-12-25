#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Object/Sprite/SpriteBase.h"

class EnemyManager;
class PlayableCharacterBase;

/// 画面に映っていない近くの敵の方向を、主役の膝の高さに水平な矢印で示す。壁の向こうでも画面内なら示さない。
/// 外観と範囲は assets/settings/offscreen_enemy_indicator.json。
class OffscreenEnemyIndicator final : public SpriteBase
{
public:
    /// enemies は同じ世界の敵。このオブジェクトより長く生存する。
    OffscreenEnemyIndicator(std::weak_ptr<PlayableCharacterBase> player, const EnemyManager& enemies);
    bool Initialize(std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }
    /// 矢印は主役の周りに並ぶので、主役の位置で並べる。
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override;

private:
    struct Arrow
    {
        // 主役から敵への水平な単位方向。
        DirectX::SimpleMath::Vector3 Direction;
        float Opacity = 0.0f;
    };

    std::weak_ptr<PlayableCharacterBase> m_Player;
    const EnemyManager& m_Enemies;
    std::vector<Arrow> m_Arrows;
    // 主役の足元から、矢印を並べる円までの高さ。
    float m_Height = 0.0f;
    float m_RingRadius = 0.0f;
    float m_MaxDistance = 0.0f;
    DirectX::SimpleMath::Color m_Color{};
};
