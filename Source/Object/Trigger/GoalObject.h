#pragma once

#include <memory>
#include "Object/ObjectBase.h"
#include "Object/Terrain/StagePlatform.h"

class PlayableCharacterBase;

// 外観は既存の箱を使い、接触だけを場面へ返す。勝利状態は保持しない。
class GoalObject final : public ObjectBase
{
public:
    GoalObject(const DirectX::SimpleMath::Vector3& size, std::weak_ptr<PlayableCharacterBase> player);
    bool Initialize(std::string& error);
    bool SetSize(const DirectX::SimpleMath::Vector3& size, std::string& error);
    void SetTransform(const Transform& transform) override;
    void Update(float deltaTime) override;
    void Draw() override { m_Visual.Draw(); }
    void DrawShadow() override { m_Visual.DrawShadow(); }
    ModelAppearance& GetModelAppearance() { return m_Visual.GetModelAppearance(); }
    void OnTriggerEnter(const CollisionEvent& event) override;
    void OnTriggerExit(const CollisionEvent& event) override;
    bool IsPlayerTouching() const;

private:
    void UpdateTrigger();
    StagePlatform m_Visual;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    ColliderId m_TriggerId = 0;
    bool m_IsPlayerTouching = false;
};
