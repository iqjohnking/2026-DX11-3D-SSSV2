#pragma once

#include <memory>
#include <string>

#include "Object/ObjectBase.h"

class Texture;

/// 地形の起伏に沿って攻撃範囲を地面へ投影する。外側の円が範囲、溜めとともに広がる内側の円が攻撃までの残り時間を示す。
/// 共通の外観は assets/settings/ground_attack_warning.json、半径や色、表示の進み具合は呼び出し側が渡す。
class GroundAttackWarning final : public ObjectBase
{
public:
    GroundAttackWarning();
    bool Initialize(std::weak_ptr<ObjectBase> owner, std::string& error);
    /// progress は溜めの始まりを 0、攻撃の瞬間を 1 とする。tint は外側の円の色。
    void Show(const DirectX::SimpleMath::Vector3& center, float radius, float progress, const DirectX::SimpleMath::Color& tint);
    void Hide() { m_IsShown = false; }
    void Update(float deltaTime) override;
    void Draw() override;
    RenderLayer GetRenderLayer() const override { return RenderLayer::WorldOverlay; }

private:
    std::weak_ptr<ObjectBase> m_Owner;
    std::shared_ptr<const Texture> m_Texture;
    std::shared_ptr<const Texture> m_FillTexture;
    DirectX::SimpleMath::Color m_Color{1.0f, 1.0f, 1.0f, 1.0f};
    DirectX::SimpleMath::Color m_FillColor{1.0f, 1.0f, 1.0f, 1.0f};
    float m_Radius = 1.0f;
    float m_FillRadius = 0.0f;
    // 中心の高さから上下この範囲の地面へ貼る。斜面の攻撃予告は切れず、敵や玩家の胴には届きにくい高さにする。
    float m_VerticalReach = 0.0f;
    bool m_IsShown = false;
    bool m_IsDrawFailureReported = false;
};
