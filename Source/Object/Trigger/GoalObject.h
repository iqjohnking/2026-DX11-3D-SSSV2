#pragma once

#include <memory>
#include "Object/ObjectBase.h"
#include "Object/Terrain/StagePlatform.h"

class PlayableCharacterBase;

/// プレイヤーが箱の判定に触れているかを場面に返す。ゴールは箱を描画し、検査点は描画しない（F2 の Triggers で見える）。
/// 勝利や機関の判定は場面が行う。
class GoalObject final : public ObjectBase
{
public:
    GoalObject(const DirectX::SimpleMath::Vector3& size, std::weak_ptr<PlayableCharacterBase> player, bool isVisible = true);
    bool Initialize(std::string& error);
    bool SetSize(const DirectX::SimpleMath::Vector3& size, std::string& error);
    void OnTransformApplied() override;
    void Update(float deltaTime) override;
    void Draw() override;
    void DrawShadow() override;
#if defined(_DEBUG)
    bool GetEditorModelBounds(BoundingBoxAABB& outBounds, DirectX::SimpleMath::Matrix& outWorld) const override;
#endif
    /// 箱の描画に使う距離フェードの状態を返す。ステージの設定ではゴールをカメラの衝突回避と遮蔽フェードの対象から外す。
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
    bool m_IsVisible = true;
};
