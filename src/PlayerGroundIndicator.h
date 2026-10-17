#pragma once

#include <vector>
#include "SpriteBase.h"

class CharacterBase;
class CollisionSystem;

// 地面の着地点表示と、二段ジャンプの位置に残る魔法陣を描く。
class PlayerGroundIndicator final : public SpriteBase
{
public:
    PlayerGroundIndicator(const std::shared_ptr<CharacterBase>& character, const CollisionSystem& collision);
    bool Initialize(std::string& error);
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldTransparent; }

private:
    struct JumpCircle
    {
        DirectX::SimpleMath::Vector3 Position;
        float AgeSeconds = 0.0f;
    };
    // 追跡対象の寿命は延長しない。CollisionSystem は共用インスタンスを参照する。
    std::weak_ptr<CharacterBase> m_Character;
    const CollisionSystem& m_Collision;
    DirectX::SimpleMath::Vector3 m_SurfaceNormal = DirectX::SimpleMath::Vector3::Up;
    float m_Angle = 0.0f;
    bool m_HasSurface = false;
    // V1 と同じく高さの閾値は表示開始だけに使い、着地するまで表示を維持する。
    bool m_Shown = false;
    float m_Opacity = 0.0f;
    bool m_WasDoubleJump = false;
    std::vector<JumpCircle> m_JumpCircles;
};
