#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <atomic>

#include "Audio/AudioSource.h"
#include "Camera/CameraInteractionState.h"
#include "Object/Character/EnemyBase.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationController.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"

class Skeleton;
class SkinnedModel;
class Shader;
class CollisionSystem;
class ObjectManager;

/// 種類ごとに決まり、実行中に変わらない性質。派生クラスが自分の分を一か所に書き、構築と先読みの両方へ渡す。
struct EnemyRobotTraits
{
    const char* ModelPath = "";
    /// 放電の動作を読む。
    bool HasElectricDischarge = false;
    /// 跳び蹴りの動作を読む。
    bool HasJumpKick = false;
    /// 地面を歩かず、浮いて移動する。
    bool IsFlying = false;
    /// 出手の順番を近戦の組で数える。false なら射撃の組。
    bool IsMelee = false;
    /// 標的に気付くと頭上に印を出し、近くの仲間と知らせ合う（EnemyAlertSign）。
    bool HasAlertSign = false;

    /// この型が持つ動作か。持たない動作は素材を読まない。
    bool HasAnimation(EnemyRobotAnimationState state) const
    {
        if (state == EnemyRobotAnimationState::ElectricDischarge) return HasElectricDischarge;
        if (state == EnemyRobotAnimationState::JumpKick || state == EnemyRobotAnimationState::JumpKickLand) return HasJumpKick;
        return true;
    }
};

/// 標的を見失った後に戻る場所と、そこで向く水平の単位方向。
struct EnemyHome
{
    DirectX::SimpleMath::Vector3 Position{};
    DirectX::SimpleMath::Vector3 Forward{};
};

/// ロボット型の敵の抽象基底。資源・行動・アニメーション・判定・描画を協調する。
/// 行動の選び方（AI）と射撃時の処理は派生クラスが決める。
class EnemyRobotBase : public EnemyBase
{
public:
    void SetDefeatListener(std::function<void(std::uint64_t)> listener) { m_DefeatListener = std::move(listener); }
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    using ActionState = EnemyRobotActionState;
    ActionState GetActionState() const { return GetActionController().GetState(); }
    bool TryStartAction(ActionState state) { return GetActionController().TryStart(state); }
    /// false にすると今の行動を中断して AI を止める。被弾・死亡・移動・アニメーションは続く。
    void SetCombatEnabled(bool isEnabled);
    bool IsCombatEnabled() const { return m_IsCombatEnabled; }
    /// 配置した区域の移動設定と範囲を受け取る。軌道の経路があれば線上へ寄せ、以後の移動と吹き飛びを経路に沿わせる。
    /// areaBounds は自分では歩いて出ない範囲。空なら制限しない。
    /// flyingHeight は浮遊型が保つ地形からの高さ。空なら設定ファイルの値。
    /// この時の位置と向きを、標的を見失った後に戻る場所として覚える。
    virtual void AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> areaBounds, std::optional<float> flyingHeight);
    /// 位置が自分の区域の中か。範囲の制限がなければ常に true。
    bool IsInArea(const DirectX::SimpleMath::Vector3& position) const;
    /// 自分の区域の中で、position に水平に一番近い点。軌道の区域では線上の点。高さは position のまま。
    DirectX::SimpleMath::Vector3 FindNearestPointInArea(const DirectX::SimpleMath::Vector3& position) const;
    /// destination へ体の半径だけ進んでも、区域に留まれるか。地上型は、その先の床が区域の下へ途切れていないかも見る。
    bool CanWalkToward(const DirectX::SimpleMath::Vector3& destination) const;
    /// 足を置く点が、自分では出てはいけない場所でなければ true。飛ばされて区域の外にいる間は、区域へ近づく点なら true。
    bool CanStepOnto(const DirectX::SimpleMath::Vector3& footing) const;
    /// 自分で動く速度を、区域の端で止まるように削る。端に沿う分は残す。
    DirectX::SimpleMath::Vector3 LimitVelocityToArea(const DirectX::SimpleMath::Vector3& velocity, float deltaTime) const;
    /// 標的を見失った後に戻る場所。区域の設定を受け取るまでは空。
    const std::optional<EnemyHome>& GetHome() const { return m_Home; }
    /// 戻る途中で、この秒数だけ近づけなければ諦めてその場に止まる。
    float GetReturnStuckSeconds() const { return m_ReturnStuckSeconds; }
    /// 帰還先に着いたと見なす距離。
    float GetReturnArrivalDistance() const { return m_ReturnArrivalDistance; }
    /// 帰還先に近づいたと見なす距離。
    float GetReturnProgressDistance() const { return m_ReturnProgressDistance; }
    /// 生成か配置の編集の後、まだ区域の設定を受け取っていなければ false。
    bool IsAreaAssigned() const { return m_IsAreaAssigned; }
    bool IsMelee() const { return m_Traits.IsMelee; }
    bool HasAlertSign() const { return m_Traits.HasAlertSign; }
    /// 感嘆符を出す秒数。出している間は行動を始めない。感嘆符を出さない敵では何もしない。
    void SetAlertSeconds(float seconds)
    {
        if (m_Traits.HasAlertSign)
        {
            m_TargetMemory.SetAlertSeconds(seconds);
        }
    }
    /// 出手中か、出手のために詰めている。順番の数え方に使う。
    virtual bool IsEngaging() const { return false; }
    /// 標的を見ているか、見失った後もまだ追っている。
    bool IsAwareOfTarget() const { return m_TargetMemory.HasTarget(); }
    /// 狙う相手。消えていれば空。
    std::shared_ptr<CharacterBase> GetTarget() const { return m_Target.lock(); }
    /// 標的の記憶。AI が毎フレーム書き、仲間への知らせもここへ書く。
    EnemyTargetMemory& GetTargetMemory() { return m_TargetMemory; }
    const EnemyTargetMemory& GetTargetMemory() const { return m_TargetMemory; }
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
    /// 演出用に動作だけを再生する。行動は待機のまま変えず、再生し終えると待機の動作へ戻る。生きていて待機中でなければ false。
    /// 倒れた敵にも使え、再生し終えた姿勢で止まる。死亡動作を置き換えるので、消すには Explode を呼ぶ。
    bool PlayPresentationAnimation(EnemyRobotAnimationState state);
    /// 演出用に、動きを止めてその場所へ立たせる。倒れた敵も待機の姿勢に戻す。yawRadians は 0 で -Z を向く。
    bool PlaceForPresentation(const DirectX::SimpleMath::Vector3& position, float yawRadians);
    /// 爆発して世界から消える。死亡動作の終わりか、演出が呼ぶ。
    void Explode();
    /// 命中直前の攻撃予告の音。対処の種類で鳴らし分ける。
    static void PlayAttackWarningSound(AttackWarningType type);
    /// 足元から体の高さの半分だけ上の位置。
    DirectX::SimpleMath::Vector3 GetBodyCenter() const;
    bool SetActionSettings(const EnemyRobotActionSettingsSet& actions);
    virtual bool Initialize(std::string& error);
    void SetActive(bool isActive) override;
    void OnTransformApplied() override;
    void Update(float deltaTime) override;
    /// 決まった回数だけジャストパリィされると、攻撃をやめて崩れる。
    bool OnAttackParried() override;
    /// 放電している間は踏ん張り、少なくとも Medium として受ける。崩れている間は重さが効かない。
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
    EnemyRobotBase(const EnemyRobotTraits& traits, std::weak_ptr<CharacterBase> target);
    ~EnemyRobotBase() override;
    /// 共用素材だけを先に読み、オブジェクトや発射元は作らない。派生側の PreloadResources から呼ぶ。
    static bool PreloadResources(const EnemyRobotTraits& traits, const std::string& deathEffect,
        const std::atomic_bool& cancelled, std::string& error);
    /// 派生側で設定を読み、必要な資源を確認する。共通の初期化はこの後に行う。
    virtual bool InitializeVariant(EnemyRobotData& outData, std::string& error) = 0;
    // 骨格とアニメーションが揃った後に、派生型のモデル用エフェクトを初期化する。
    virtual bool InitializeModelEffects(const Skeleton&, std::string&) { return true; }
    // 行動層の Update より先に毎フレーム呼ぶ。次の行動を選んで行動層へ要求する。
    virtual void UpdateAI(float deltaTime) = 0;
    /// 射撃動作の "Shoot" 通知。射撃する型が一波を撃つ。
    virtual void OnShootEvent() {}
    void ApplyHitReaction(const HitInfo& hit, bool isSurvived) override;
    void OnMovedByAttack() override;
    void OnDeath() override;
    virtual EnemyRobotActionControllerBase& GetActionController() = 0;
    virtual const EnemyRobotActionControllerBase& GetActionController() const = 0;
    const StageCollisionData& GetStageCollision() const;
    DirectX::SimpleMath::Matrix GetModelWorld() const;
    // 以下の三つは、移動や狙いに合わせて機体を傾ける型だけが上書きする。
    /// 行動の更新の後、判定を合わせる前に毎フレーム呼ぶ。
    virtual void UpdateTilt(float deltaTime) { (void)deltaTime; }
    /// 機体の傾き。ワールド行列の前に掛ける。
    virtual DirectX::SimpleMath::Matrix GetTiltLocal() const { return DirectX::SimpleMath::Matrix::Identity; }
    /// 受傷判定を機体と一緒に傾ける。地形と押し合いの判定は直立のまま。
    virtual void TiltHurtCapsule(BoundingCapsule& capsule) const { (void)capsule; }

private:
    std::function<void(std::uint64_t)> m_DefeatListener;
    std::function<bool()> m_TurnQuery;
    EnemyRobotWaitingSettings m_Waiting{};
    EnemyRobotParrySettings m_Parry{};
    // 前に崩れてからジャストパリィされた回数。
    int m_ParriedCount = 0;
    friend class EnemyRobotActionControllerBase;
    void UpdateBodyAndHurtColliders();
    // 区域の範囲の中で、position に水平に一番近い点。範囲の制限がなければ position のまま。
    DirectX::SimpleMath::Vector3 ClampToAreaBounds(const DirectX::SimpleMath::Vector3& position) const;
    CameraInteractionState m_CameraInteraction;
    const EnemyRobotTraits m_Traits;
    const std::weak_ptr<CharacterBase> m_Target;
    // 派生クラスの AI が構築時から借用する。
    EnemyTargetMemory m_TargetMemory;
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
    std::vector<BoundingBoxAABB> m_AreaBounds;
    std::optional<EnemyHome> m_Home;
    float m_ReturnStuckSeconds = 0.0f;
    float m_ReturnArrivalDistance = 0.0f;
    float m_ReturnProgressDistance = 0.0f;
    EnemyRobotBodySettings m_Body{};
    float m_ModelScale = 1.0f;
    ParticleEffect m_DeathParticles;
    void PlayAnimationEvent(const AnimationPlaybackEvent& event);
    void StopAnimationEvents();
    AnimationPlaybackId m_EventPlaybackId = 0;
    std::map<std::string, std::unique_ptr<ParticleEffect>> m_EventParticles;
    std::vector<std::unique_ptr<AudioSource>> m_EventSounds;
    AudioSource m_MoveSound;
};
