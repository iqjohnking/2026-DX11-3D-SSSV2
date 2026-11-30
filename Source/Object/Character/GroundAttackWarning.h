#pragma once

#include <memory>
#include <string>

#include "Object/ObjectBase.h"

class ObjectManager;
class Texture;

// 予告範囲を地面へ投影する（地形の起伏に沿う）。半径と表示する時間は攻撃側が決める。
class GroundAttackWarning final : public ObjectBase
{
public:
    explicit GroundAttackWarning(ObjectManager& objects);
    bool Initialize(std::weak_ptr<ObjectBase> owner, std::string& error);
    void Show(const DirectX::SimpleMath::Vector3& center, float radius, float progress, const DirectX::SimpleMath::Color& tint);
    void Hide() { m_IsShown = false; }
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    ObjectManager& m_Objects;
    std::weak_ptr<ObjectBase> m_Owner;
    std::shared_ptr<const Texture> m_Texture;
    DirectX::SimpleMath::Color m_Color{1.0f, 1.0f, 1.0f, 1.0f};
    float m_Radius = 1.0f;
    bool m_IsShown = false;
    bool m_IsDrawFailureReported = false;
};
