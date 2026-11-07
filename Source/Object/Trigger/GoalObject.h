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
    // 外観の箱が距離フェードを描画するので、その状態をそのまま公開する。Goal の触発領域は避障・遮蔽に参加しない。
    CameraInteractionState* GetCameraInteractionState() override { return m_Visual.GetCameraInteractionState(); }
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
