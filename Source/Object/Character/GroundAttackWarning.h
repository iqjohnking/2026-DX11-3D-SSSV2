#pragma once

#include <memory>
#include <string>

#include "Object/ObjectBase.h"

class Texture;

// 予告範囲を地面へ投影する（地形の起伏に沿う）。全敵人で共用し、外観は assets/settings/attack_warning.json、半径・色・表示する時間は攻撃側が決める。
class GroundAttackWarning final : public ObjectBase
{
public:
    GroundAttackWarning();
    bool Initialize(std::weak_ptr<ObjectBase> owner, std::string& error);
    void Show(const DirectX::SimpleMath::Vector3& center, float radius, float progress, const DirectX::SimpleMath::Color& tint);
    void Hide() { m_IsShown = false; }
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    std::weak_ptr<ObjectBase> m_Owner;
    std::shared_ptr<const Texture> m_Texture;
    DirectX::SimpleMath::Color m_Color{1.0f, 1.0f, 1.0f, 1.0f};
    float m_Radius = 1.0f;
    // 中心の高さから上下この範囲の地面へ貼る。斜面の予告は切れず、敵や玩家の胴には届きにくい高さにする。
    float m_VerticalReach = 0.0f;
    bool m_IsShown = false;
    bool m_IsDrawFailureReported = false;
};
