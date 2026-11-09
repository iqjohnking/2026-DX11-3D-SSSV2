#pragma once

#include <array>
#include <atomic>
#include <cstddef>

#include "Camera/CameraInteractionState.h"
#include "Object/Character/EnemyBase.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionController.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationController.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Particles/ParticleEmitter.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"

class SkinnedModel;
class Shader;
class CollisionSystem;
class ObjectManager;

// ロボット型の敵の抽象基底。資源・行動・アニメーション・判定・描画を協調する。
// 行動の選び方（AI）と射撃時の処理は派生クラスが決める。
class EnemyRobotBase : public EnemyBase
{
public:
    // 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(bool isMelee, const std::atomic_bool& cancelled, std::string& error);
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    using ActionState = EnemyRobotActionState;
    ActionState GetActionState() const { return m_ActionController.GetState(); }
    bool TryStartAction(ActionState state) { return m_ActionController.TryStart(state); }
    EnemyRobotAnimationController& GetAnimationController() { return m_Animation; }
    const EnemyRobotAnimationController& GetAnimationController() const { return m_Animation; }
    // Initialize が設定ファイルから読み込む。再初期化は復活や再読込には使わない。
    EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() { return m_AnimationDefinitions; }
    const EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() const { return m_AnimationDefinitions; }
    const EnemyRobotActionSettingsSet& GetActionSettings() const { return m_ActionSettings; }
    const EnemyRobotElectricAttackSettings& GetElectricAttackSettings() const { return m_ElectricAttackSettings; }
    bool SetActionSettings(const EnemyRobotActionSettingsSet& actions);
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) override;
    void SetActive(bool isActive) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void DrawShadow() override;
    // 敵は避障・遮蔽・距離フェードの対象なので、カメラ設定と遮蔽の不透明度を持つ。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }

protected:
    // 最大体力は Initialize で設定ファイルから設定する。
    EnemyRobotBase(ObjectManager& objects, CollisionSystem& collision, std::shared_ptr<ParticleManager> particles, bool isMelee);
    // 派生側で設定を読み、必要な資源を確認する。共通の初期化はこの後に行う。
    virtual bool InitializeVariant(EnemyRobotData& outData, std::string& error) = 0;
    // 行動層の Update より先に毎フレーム呼ぶ。次の行動を選んで行動層へ要求する。
    virtual void UpdateAI(float deltaTime) = 0;
    // 射撃アニメーションの "Shoot" 通知。既定では何もしない。
    virtual void OnShootEvent() {}
    virtual void OnElectricChargeStarted() {}
    virtual void OnElectricDischarge() {}
    virtual void OnElectricAttackEnded() {}
    void SetElectricChargeArcsEnabled(bool isEnabled);
    void ApplyHitReaction(const HitInfo& hit, bool isSurvived) override;
    void OnDeath() override;
    EnemyRobotActionController& GetActionController() { return m_ActionController; }
    ObjectManager& GetObjectManager() { return m_Objects; }
    // 足元から体の高さの半分だけ上の位置。
    DirectX::SimpleMath::Vector3 GetBodyCenter() const;

private:
    friend class EnemyRobotActionController;
    void UpdateBodyAndHurtColliders();
    void UpdateElectricArcs();
    void FinishDeath();
    DirectX::SimpleMath::Matrix GetModelWorld() const;
    CameraInteractionState m_CameraInteraction;
    const bool m_IsMelee;
    ObjectManager& m_Objects;
    CollisionSystem& m_Collision;
    // Animator が借用する骨格を、再生状態より長く保持する。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    EnemyRobotAnimationDefinitionSet m_AnimationDefinitions;
    EnemyRobotAnimationController m_Animation;
    EnemyRobotActionSettingsSet m_ActionSettings;
    EnemyRobotElectricAttackSettings m_ElectricAttackSettings;
    EnemyRobotActionController m_ActionController;
    SkinningPalette m_SkinningPalette;
    ModelAppearance m_Appearance;
    ColliderId m_BodyColliderId = 0;
    ColliderId m_HurtColliderId = 0;
    float m_HitFlashRemaining = 0.0f;
    EnemyRobotBodySettings m_Body{};
    ParticleEmitter m_DeathParticles;
    static constexpr std::size_t kElectricArcSectionsPerRod = 4;
    static constexpr std::size_t kElectricArcsPerRod = kElectricArcSectionsPerRod * 2;
    std::array<ParticleEmitter, kElectricArcsPerRod> m_LeftElectricArcs;
    std::array<ParticleEmitter, kElectricArcsPerRod> m_RightElectricArcs;
    ParticleEmitter m_LeftChargeArc;
    ParticleEmitter m_RightChargeArc;
    std::size_t m_LeftArmBoneIndex = 0;
    std::size_t m_RightArmBoneIndex = 0;
};
