#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include <atomic>

#include "Audio/AudioSource.h"
#include "Camera/CameraInteractionState.h"
#include "Object/Character/EnemyBase.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationController.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"

class Skeleton;
class SkinnedModel;
class Shader;
class CollisionSystem;
class ObjectManager;

/// ロボット型の敵の抽象基底。資源・行動・アニメーション・判定・描画を協調する。
/// 行動の選び方（AI）と射撃時の処理は派生クラスが決める。
class EnemyRobotBase : public EnemyBase
{
public:
    enum class Variant { Melee, Ranged, Flying, Boss };
    /// 放電の動作を読む種類。
    static bool HasElectricDischarge(Variant variant) { return variant == Variant::Melee || variant == Variant::Boss; }
    bool IsFlying() const { return m_Variant == Variant::Flying; }
    void SetDefeatListener(std::function<void(std::uint64_t)> listener) { m_DefeatListener = std::move(listener); }
    /// 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(Variant variant, const std::atomic_bool& cancelled, std::string& error);
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    using ActionState = EnemyRobotActionState;
    ActionState GetActionState() const { return GetActionController().GetState(); }
    bool TryStartAction(ActionState state) { return GetActionController().TryStart(state); }
    /// false にすると今の行動を中断して AI を止める。被弾・死亡・移動・アニメーションは続く。
    void SetCombatEnabled(bool isEnabled);
    bool IsCombatEnabled() const { return m_IsCombatEnabled; }
    /// 配置した区域の移動設定と戦闘範囲を受け取る。軌道の経路があれば線上へ寄せ、以後の移動と吹き飛びを経路に沿わせる。
    /// engageBounds は標的を見つけられる範囲。空なら制限しない。
    /// flyingHeight は浮遊型が保つ地形からの高さ。空なら設定ファイルの値。
    void AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> engageBounds, std::optional<float> flyingHeight = std::nullopt);
    /// 位置が戦闘範囲の中か。
    bool CanEngage(const DirectX::SimpleMath::Vector3& position) const;
    /// 生成か配置の編集の後、まだ区域の設定を受け取っていなければ false。
    bool IsAreaAssigned() const { return m_IsAreaAssigned; }
    bool IsMelee() const { return m_Variant == Variant::Melee; }
    /// 出手中か、出手のために詰めている。順番の数え方に使う。
    virtual bool IsEngaging() const { return false; }
    /// 標的を見ているか、見失った後もまだ追っている。
    virtual bool IsAwareOfTarget() const { return false; }
    /// 出手の順番が空いているかの問い合わせ先。未設定なら常に空いている。
    void SetTurnQuery(std::function<bool()> query) { m_TurnQuery = std::move(query); }
    bool CanTakeTurn() const { return !m_TurnQuery || m_TurnQuery(); }
    const EnemyRobotWaitingSettings& GetWaitingSettings() const { return m_Waiting; }
    EnemyRobotAnimationController& GetAnimationController() { return m_Animation; }
    const EnemyRobotAnimationController& GetAnimationController() const { return m_Animation; }
    // Initialize が設定ファイルから読み込む。再初期化は復活や再読込には使わない。
    EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() { return m_AnimationDefinitions; }
    const EnemyRobotAnimationDefinitionSet& GetAnimationDefinitions() const { return m_AnimationDefinitions; }
    const EnemyRobotActionSettingsSet& GetActionSettings() const { return m_ActionSettings; }
    /// 演出で使える動作か。素材を持ち、繰り返さない動作だけ。
    bool CanPlayPresentationAnimation(EnemyRobotAnimationState state) const;
    /// 演出用に動作だけを再生する。行動は待機のまま変えず、再生し終えると待機の動作へ戻る。待機中でなければ false。
    bool PlayPresentationAnimation(EnemyRobotAnimationState state);
    /// 足元から体の高さの半分だけ上の位置。
    DirectX::SimpleMath::Vector3 GetBodyCenter() const;
    bool SetActionSettings(const EnemyRobotActionSettingsSet& actions);
    virtual bool Initialize(std::string& error);
    void SetActive(bool isActive) override;
    void OnTransformApplied() override;
    void Update(float deltaTime) override;
    /// 生存中は被弾動作に切り替える。打ち上げ中は行動と AI の毎フレーム処理を止め、移動とアニメーションは更新する。
    void StartLift(HitStrength strength, float height, float riseSeconds, float holdSeconds = 0.0f) override;
    /// 放電している間は踏ん張り、少なくとも Medium として受ける。
    CharacterWeight GetHitWeight() const override;
    void Draw() override;
    void DrawShadow() override;
#if defined(_DEBUG)
    bool GetEditorModelBounds(BoundingBoxAABB& outBounds, DirectX::SimpleMath::Matrix& outWorld) const override;
#endif
    /// 敵は避障・遮蔽・距離フェードの対象なので、カメラ設定と遮蔽の不透明度を持つ。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }

protected:
    // 最大体力は Initialize で設定ファイルから設定する。
    explicit EnemyRobotBase(Variant variant);
    /// 派生側で設定を読み、必要な資源を確認する。共通の初期化はこの後に行う。
    virtual bool InitializeVariant(EnemyRobotData& outData, std::string& error) = 0;
    // 骨格とアニメーションが揃った後に、派生型のモデル用エフェクトを初期化する。
    virtual bool InitializeModelEffects(const Skeleton&, std::string&) { return true; }
    // 行動層の Update より先に毎フレーム呼ぶ。次の行動を選んで行動層へ要求する。
    virtual void UpdateAI(float deltaTime) = 0;
    void ApplyHitReaction(const HitInfo& hit, bool isSurvived) override;
    void OnDeath() override;
    virtual EnemyRobotActionControllerBase& GetActionController() = 0;
    virtual const EnemyRobotActionControllerBase& GetActionController() const = 0;
    const StageCollisionData& GetStageCollision() const;
    DirectX::SimpleMath::Matrix GetModelWorld() const;
    /// 機体の傾き。ワールド行列の前に掛ける。傾かない型は単位行列。
    DirectX::SimpleMath::Matrix GetTiltLocal() const;
    /// 浮遊型が機首で狙う仰角。狙っていなければ空。
    virtual std::optional<float> GetAimPitch() const { return std::nullopt; }
    /// 浮遊型が保つ、真下の地形からの高さ。区域の指定か設定ファイルの値。
    float GetHoverHeight() const { return m_HoverHeight; }

private:
    std::function<void(std::uint64_t)> m_DefeatListener;
    std::function<bool()> m_TurnQuery;
    EnemyRobotWaitingSettings m_Waiting{};
    friend class EnemyRobotActionControllerBase;
    void UpdateBodyAndHurtColliders();
    void FinishDeath();
    void UpdateTilt(float deltaTime);
    CameraInteractionState m_CameraInteraction;
    const Variant m_Variant;
    // 浮遊型が保つ、真下の地形からの高さ。設定ファイルの値を区域が上書きする。
    float m_DefaultHoverHeight = 0.0f;
    float m_HoverHeight = 0.0f;
    EnemyRobotTiltSettings m_Tilt{};
    float m_TiltAngle = 0.0f;
    // Animator が借用する骨格を、再生状態より長く保持する。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    EnemyRobotAnimationDefinitionSet m_AnimationDefinitions;
    EnemyRobotAnimationController m_Animation;
    // 演出で始めた再生。終わったら待機の動作へ戻す目印。
    AnimationPlaybackId m_PresentationPlaybackId = 0;
    EnemyRobotActionSettingsSet m_ActionSettings;
    SkinningPalette m_SkinningPalette;
    ModelAppearance m_Appearance;
    ColliderId m_BodyColliderId = 0;
    ColliderId m_HurtColliderId = 0;
    float m_HitFlashRemaining = 0.0f;
    bool m_IsCombatEnabled = true;
    bool m_IsAreaAssigned = false;
    std::vector<BoundingBoxAABB> m_EngageBounds;
    EnemyRobotBodySettings m_Body{};
    float m_ModelScale = 1.0f;
    ParticleEffect m_DeathParticles;
    AudioSource m_MoveSound;
};
