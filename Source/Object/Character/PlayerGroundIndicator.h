#pragma once

#include "Object/Character/GroundIndicatorSettingsLoader.h"
#include "Object/Sprite/SpriteBase.h"

class CharacterBase;

/// 空中で足元の真下にある面へ魔法陣を表示する。二段ジャンプの円は DoubleJumpCircles が描く。
class PlayerGroundIndicator final : public SpriteBase
{
public:
    explicit PlayerGroundIndicator(const std::shared_ptr<CharacterBase>& character);
    static std::shared_ptr<const Texture> LoadCircleTexture(std::string& error);
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    // 追跡対象の寿命は延長しない。
    std::weak_ptr<CharacterBase> m_Character;
    PlayerGroundIndicatorSettings m_Settings{};
    DirectX::SimpleMath::Vector3 m_SurfaceNormal = DirectX::SimpleMath::Vector3::Up;
    float m_Angle = 0.0f;
    bool m_IsSurfacePresent = false;
    // V1 と同じく高さの閾値は表示開始だけに使い、着地するまで表示を維持する。
    bool m_IsShown = false;
    float m_Opacity = 0.0f;
};
