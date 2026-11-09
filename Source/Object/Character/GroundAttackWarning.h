#pragma once

#include <memory>

#include "Object/Sprite/SpriteBase.h"

class ObjectManager;

// 予告範囲を地面に描く。半径と表示する時間は攻撃側が決める。
class GroundAttackWarning final : public SpriteBase
{
public:
    explicit GroundAttackWarning(ObjectManager& objects);
    bool Initialize(std::weak_ptr<ObjectBase> owner, std::string& error);
    void Show(const DirectX::SimpleMath::Vector3& center, float radius, float progress, const DirectX::SimpleMath::Color& tint);
    void Hide() { SetVisible(false); }
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    ObjectManager& m_Objects;
    std::weak_ptr<ObjectBase> m_Owner;
};
