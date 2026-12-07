#pragma once

#include <memory>
#include <vector>
#include "Object/Character/GroundIndicatorSettingsLoader.h"
#include "Object/Sprite/SpriteBase.h"

class CharacterBase;

/// 二段ジャンプの踏み切り位置に残る魔法陣。出現位置に固定し、広がりながら消える。
/// 貼図と調整値は着地点表示（PlayerGroundIndicator）と共用する。
class DoubleJumpCircles final : public SpriteBase
{
public:
    explicit DoubleJumpCircles(const std::shared_ptr<CharacterBase>& character);
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    DirectX::SimpleMath::Vector3 GetRenderSortPosition() const override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    struct Circle
    {
        Transform LocalTransform;
        float AgeSeconds = 0.0f;
    };
    // 追跡対象の寿命は延長しない。
    std::weak_ptr<CharacterBase> m_Character;
    PlayerGroundIndicatorSettings m_Settings{};
    bool m_IsPreviousFrameDoubleJump = false;
    std::vector<Circle> m_Circles;
};
