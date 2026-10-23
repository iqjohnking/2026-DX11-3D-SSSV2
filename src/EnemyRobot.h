#pragma once

#include "EnemyBase.h"
#include "ModelAppearance.h"
#include "EnemyRobotActionController.h"
#include "EnemyRobotAIController.h"
#include "EnemyRobotAnimationController.h"
#include "SkinningPalette.h"
#include "ParticleEmitter.h"
#include "EnemyRobotDataLoader.h"

class SkinnedModel;
class Shader;
class CollisionSystem;
class ObjectManager;

// 資源・行動・アニメーション・判定・描画を協調する基本の敵。
class EnemyRobot final : public EnemyBase
{
public:
    EnemyRobot(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles);
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    using ActionState = EnemyRobotActionState;
    ActionState GetActionState() const { return m_ActionController.GetState(); }
    bool TryStartAction(ActionState state) { return m_ActionController.TryStart(state); }
    EnemyRobotAnimationController& GetAnimationController() { return m_Animation; }
    const EnemyRobotAnimationController& GetAnimationController() const { return m_Animation; }
    // Initialize が資料檔から読み込む。再初期化は復活や再読込には使わない。
    EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() { return m_AnimationDefinitions; }
    const EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() const { return m_AnimationDefinitions; }
    const EnemyRobotActionSettingsSet& GetActionSettings() const { return m_ActionSettings; }
    bool SetActionSettings(const EnemyRobotActionSettingsSet& actions);
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void DrawShadow() override;

protected:
    void ApplyHitReaction(const HitInfo& hit, bool survived) override;
    void OnDeath() override;

private:
    friend class EnemyRobotActionController;
    void UpdateHurtCollider();
    void FinishDeath();
    DirectX::SimpleMath::Matrix GetModelWorld() const;
    ObjectManager& m_Objects;
    CollisionSystem& m_Collision;
    // Animator が借用する骨格を、再生状態より長く保持する。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    EnemyRobotAnimationDefinitionSet m_AnimationDefinitions;
    EnemyRobotAnimationController m_Animation;
    EnemyRobotActionSettingsSet m_ActionSettings;
    EnemyRobotActionController m_ActionController;
    // 行動層を借用するため、m_ActionController より後に宣言する。
    EnemyRobotAIController m_AIController;
    SkinningPalette m_SkinningPalette;
    ModelAppearance m_Appearance;
    ColliderId m_HurtColliderId = 0;
    float m_HitFlashRemaining = 0.0f;
    EnemyRobotBodySettings m_Body{};
    ParticleEmitter m_DeathParticles;
};