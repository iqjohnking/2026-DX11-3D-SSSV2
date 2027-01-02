#pragma once

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Camera/CameraInteractionState.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/Lucian/LucianLockOn.h"
#include "Object/Character/Lucian/Action/LucianActionController.h"
#include "Object/Character/Lucian/Animation/LucianAnimationController.h"
#include "Object/Character/Lucian/Animation/LucianExpression.h"
#include "Object/Character/Lucian/Animation/LucianSecondaryMotion.h"
#include "Object/Character/Lucian/Camera/LucianCameraOffsets.h"
#include "Object/Character/Lucian/Combat/LucianAttackColliders.h"
#include "Object/Character/Lucian/Data/LucianCharacterData.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Object/Character/Lucian/Effects/LucianActionEffects.h"
#include "Object/Character/Lucian/Effects/LucianAfterimages.h"
#include "Object/Character/Lucian/Effects/LucianPhantomSwords.h"
#include "Object/Character/Lucian/Equipment/LucianDrone.h"
#include "Object/Character/Lucian/Equipment/LucianDroneBeam.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"

class SkinnedModel;
struct SkinnedMeshReplacement;
struct FaceSDFDrawData;
class Shader;
class BulletManager;
class EnemyManager;
class ObjectManager;
class CollisionSystem;
class InputActions;
enum class InputAction;

/// Lucian 本体。資源・入力・Action制御・姿勢・装備・描画を協調する。
class LucianCharacter final : public PlayableCharacterBase
{
public:
    using ActionState = LucianActionController::ActionState;
    using ActionResult = LucianActionController::StartResult;
    // モードは行動・Animationから独立し、刀の位置と接地時の待機を決める。
    enum class Mode { Normal, Combat };

    // ===== 生成・更新 =====
    /// 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    /// bullets と enemies は同じ世界の管理者。弾は子機の射撃、敵はロックオンの候補と交戦の判断に使う。
    LucianCharacter(BulletManager& bullets, const EnemyManager& enemies);
    bool Initialize(std::string& error);
    void Update(float deltaTime) override;
    void UpdateFrame(float gameDeltaTime, float realDeltaTime) override;
    void OnTransformApplied() override;
    void OnInheritedTransformChanged() override;
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged) override;
    void LatchInputDuringHitStop() override;

    // ===== 設定 =====
    const LucianActionSettingsSet& GetActionSettings() const { return m_ActionSettings; }
    /// 動作設定の内容と既存の素材定義との互換性を確認してから、再生設定とジャンプ初速を更新する。
    bool SetActionSettings(const LucianActionSettingsSet& actionSettingsSet);
    const LucianAnimationDefinitionSet& GetAnimationDefinitions() const { return m_AnimationDefinitions; }
    bool SetAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions);
    LucianAnimationController& GetAnimationController() { return m_AnimationController; }
    const LucianAnimationController& GetAnimationController() const { return m_AnimationController; }

    // ===== モード・Action =====
    bool IsCombatModeActive() const { return m_Mode == Mode::Combat; }
    void SetMode(Mode mode);
    ActionState GetActionState() const { return m_ActionController.GetActionState(); }
    /// 動作の即時開始を要求する。開始条件と接続規則を確認し、開始、拒否、未実装のいずれかを返す。
    ActionResult TryStartAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    ActionResult TryInteract();
    void GetActionHints(std::vector<ActionHint>& outHints) const override;
    bool IsJustEvadeMessageVisible() const override { return m_JustEvadeMessageRemainingSeconds > 0.0f; }
    std::optional<SpecialCooldown> GetSpecialCooldown() const override;
    float GetGameTimeScale() const override
    {
        return m_ActionController.GetSlowMotionTimeScale();
    }

    // ===== ロックオン・カメラ =====
    ActionResult TryToggleLockOn();
    ActionResult TryChangeLockOnTarget(const DirectX::SimpleMath::Vector2& switchDirection);
    /// 右、いなければ下の敵へ切り替える。isReversed なら左、いなければ上。
    ActionResult TryCycleLockOnTarget(bool isReversed);
    /// 保存しているロックオン対象の ID。対象が未設定なら 0。
    std::uint64_t GetLockOnTargetId() const override { return m_LockOn.GetTargetId(); }
    /// 保存した ID で対象を探し、有効な受撃判定の中心を返す。受撃判定がなければ体のカプセルの中心を使う。
    /// 対象が失効していれば std::nullopt。カメラと子機は同じ位置を使う。
    std::optional<DirectX::SimpleMath::Vector3> GetLockOnTargetPosition() const override;
    std::optional<DirectX::SimpleMath::Vector3> GetLockOnCandidatePosition() const override;
    DirectX::SimpleMath::Vector3 GetCameraPivotOffset() const override { return m_CameraOffsets.GetPivotOffset(); }
    const CameraLockFramingSettings& GetCameraLockFramingSettings() const override { return m_LockFraming; }
    /// 主役は距離フェードだけを使う。避障と遮蔽の対象にはならない（場面の読み込みで禁止している）。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }

    // ===== 衝突 =====
    /// 衝突通知を送る前に、ジャスト回避の判定を受け付けるか決め、通常の命中より先に処理するよう優先度を設定する。
    /// ジャスト回避済みの攻撃の同じ発動は、ジャスト回避を再び起こさず、設定により受撃判定にも当てない。
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnTriggerEnter(const CollisionEvent& event) override;
    void OnTriggerStay(const CollisionEvent& event) override { OnTriggerEnter(event); }
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;

    // ===== 足跡 =====
    // 歩き・小走り・走りの接地は足踏みイベントで処理する。
    bool IsFootstepTimed() const override { return true; }
    /// 移動後のワールド座標 position で、予約した足音・足跡・粒子を処理する。map がなければ足跡は残さない。
    void HandleFootsteps(const Vector3& position, const FootprintStepSettings& settings, FootprintMap* map) override;
    /// このフレームに足跡を残す蹴り出しが発生していれば true。
    bool HasFootprintPushOffThisFrame() const override { return m_HasGroundPushedOffThisFrame; }
    /// 重攻撃の突進中に足元の粒子を出す間隔をワールド単位で返す。出さないときは 0。
    float GetDashFootContactSpacing() const override
    { return (m_IsRushDustActiveThisFrame && m_DashFootEffect) ? m_DashFootEffectSpacing : 0.0f; }
    /// 着地や蹴り出しに対応する粒子をワールド座標 position で発射する。
    void OnFootprintContact(const Vector3& position, FootprintContact contact) override;
    bool IsSlideFootprintAction() const override { return GetActionState() == ActionState::SpinAttack; }

    // ===== 描画・外見 =====
    void Draw() override;
    void DrawShadow() override;
    bool IsShadowCaster() const override { return IsAlive(); }
    void ApplyRenderingSettings(const LucianRenderingSettings& settings);
    void ApplyAppearancePreferences(const CharacterAppearancePreferences& preferences) override;
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    AlphaDitherParams& GetAlphaDitherParams() { return m_AlphaDitherParams; }
    const AlphaDitherParams& GetAlphaDitherParams() const { return m_AlphaDitherParams; }
    /// 剣と子機それぞれの外輪郭を設定する。通常の場面では rendering.json の種類別設定を使う。
    void SetEquipmentOutlines(const OutlineSettings& sword, const OutlineSettings& drone)
    {
        m_Sword.SetOutline(sword);
        m_Drone.SetOutline(drone);
    }
    bool IsFaceSDFEnabled() const { return m_IsFaceSDFEnabled; }
    void SetFaceSDFEnabled(bool isEnabled) { m_IsFaceSDFEnabled = isEnabled; }

    // ===== 勝利・死亡 =====
    bool CanBeginVictory(const VictoryAnimationSettings& settings) const override;
    bool BeginVictory(const VictoryAnimationSettings& settings) override;
    void UpdateVictory(float deltaTime) override;
    bool IsVictoryFinished() const override { return m_AnimationController.IsFinished(); }
    void FinishVictory() override { m_AnimationController.FinishVictory(); }
    bool PlaceForPresentation(const Vector3& position, float yawRadians) override;
    bool CanPlayPresentationAction(const std::string& name) const override;
    bool PlayPresentationAction(const std::string& name, float holdSeconds) override;
    bool IsDeathPresentationFinished() const override { return GetHealth() <= 0 && m_DeathOpacity <= 0.0f; }

    // ===== タイトル演出 =====
    /// タイトル演出の入力だけを既存 Action へ渡す。物理・姿勢の更新も共用する。
    ActionResult UpdateActionPresentation(const LucianActionController::Input& input,
        std::optional<ActionState> action, const Vector3& direction, float deltaTime);
    void ResetActionPresentation(const Transform& transform);
    /// 通常の世界更新で、配置した向きへ歩かせる。
    void SetPresentationWalkEnabled(bool isEnabled);
    bool IsActionPresentationActive() const { return m_IsActionPresentationActive; }
    void SetPresentationOpacity(float opacity) { m_PresentationOpacity = std::clamp(opacity, 0.0f, 1.0f); }

#if defined(_DEBUG)
    // ===== エディター =====
    LucianAfterimages* GetAfterimages() { return m_Afterimages.get(); }
    /// 編集対象の剣の軌跡を取得する。参照できる軌跡がなければ nullptr。
    std::shared_ptr<LucianSwordTrail> GetSwordTrail() const { return m_Sword.GetTrail(); }
    /// エフェクトの改名を、使用中の動作設定と作り終えた発射元へ反映する。動作は中断しない。
    void RenameEffects(const std::function<void(std::string& effectName)>& rename)
    {
        m_ActionSettings.VisitEffectNames(rename);
        m_ActionEffects.RenameEffects(rename);
    }
    /// 現在の設定を編集稿の初期値に使う。
    LucianRenderingSettings GetRenderingSettings() const;
    const CameraInteractionSettings& GetDroneBulletCameraInteraction() const { return m_Drone.GetBulletCameraInteraction(); }
    void SetDroneBulletCameraInteraction(const CameraInteractionSettings& settings) { m_Drone.SetBulletCameraInteraction(settings); }
    void SetJustEvadeSettings(const LucianJustEvadeSettings& settings) { m_JustEvadeSettings = settings; }
    void SetHitInvincibleSeconds(float seconds) { m_HitInvincibleSeconds = seconds; }
    void SetDroneAimCameraFollowEnabled(bool isEnabled) { m_Drone.SetAimCameraFollowEnabled(isEnabled); }
    bool IsDroneHoverEnabled() const { return m_Drone.IsHoverEnabled(); }
    void SetDroneHoverEnabled(bool isEnabled) { m_Drone.SetHoverEnabled(isEnabled); }
    const LucianSkirtSettings& GetSkirtSettings() const { return m_SecondaryMotion.GetSkirtSettings(); }
    /// スカートの揺れ方を変更する。布の構成は保つ。
    void SetSkirtSettings(const LucianSkirtSettings& settings) { m_SecondaryMotion.SetSkirtSettings(settings); }
    const BoneSpringSettings& GetEarSpringSettings() const { return m_SecondaryMotion.GetEarSpringSettings(); }
    /// 耳の揺れ方を変更する。骨の構成は保つ。
    void SetEarSpringSettings(const BoneSpringSettings& settings) { m_SecondaryMotion.SetEarSpringSettings(settings); }
    const LucianRunLeanSettings& GetRunLeanSettings() const { return m_SecondaryMotion.GetRunLeanSettings(); }
    void SetRunLeanSettings(const LucianRunLeanSettings& settings) { m_SecondaryMotion.SetRunLeanSettings(settings); }
    const LucianDroneHoldSwaySettings& GetDroneHoldSwaySettings() const { return m_SecondaryMotion.GetDroneHoldSwaySettings(); }
    void SetDroneHoldSwaySettings(const LucianDroneHoldSwaySettings& settings) { m_SecondaryMotion.SetDroneHoldSwaySettings(settings); }
    bool IsSkirtBoneSpringEnabled() const { return m_SecondaryMotion.IsSkirtBoneSpringEnabled(); }
    LucianExpression& GetExpression() { return m_Expression; }
    bool GetEditorModelBounds(BoundingBoxAABB& outBounds, DirectX::SimpleMath::Matrix& outWorld) const override;
    /// 必要な資源を先に用意し、成功後だけAction・素材定義をまとめて切り替える。
    bool ApplyEditorSettings(const LucianActionSettingsSet& actionSettingsSet,
        const LucianAnimationDefinitionSet& animationDefinitions, std::string& error);
    bool StartAnimationPreview(LucianAnimationState fromAnimation);
    void StopAnimationPreview();
#endif

protected:
    void OnBodyPushed() override;
    void OnDeath() override;
    void ApplyHitReaction(const HitInfo& hit, bool isSurvived) override;
    std::optional<int> GuardHit(const HitInfo& hit) override;
    bool IsBulletBlocked() const override { return CanJustParry(); }

private:
    friend class LucianActionController;

    // ===== 入力・移動 =====
    LucianActionController::Input ReadActionInput(const InputActions* input, const DirectX::SimpleMath::Vector3& moveInput) const;
    // このフレームに押したか、直前のヒットストップ中に押していれば true。
    bool IsActionPressed(const InputActions& input, InputAction action) const;
    // 移動スティックの値を、区画の移動方式とカメラに合わせたワールド方向へ変える。
    Vector3 GetMoveDirection(const Vector3& moveInput) const;
    Vector3 BuildMoveDirection(const Vector3& moveInput) const;
    // 区画の切替でカメラ基準の方向が変わっても、スティックを大きく変えるまで元の移動方向を保つ。
    void UpdateAreaMovementInput(const Vector3& moveInput, float deltaTime);
    // 方向保持は歩行だけに使い、攻撃・ダッシュの新しい方向入力は置き換えない。
    Vector3 GetLocomotionMoveDirection(const Vector3& inputDirection) const;
    void UpdateIndependentInput(float deltaTime);
    void UpdateSelfDestructInput(bool isHeld, bool isReleased, float deltaTime);
    void UpdateLockOn(float realDeltaTime);

    // ===== 演出 =====
    // 行動・子機の射撃・ロックオン・ジャスト回避と無敵の残りを終わらせる。画面に残った光線は消さない。
    void EndCombatForPresentation();

    // ===== 装備 =====
    // podAimInput は 2D 区画で子機の向きを決めるスティックの値。入力を受けない更新では 0。
    void UpdateWeapons(float deltaTime, const DirectX::SimpleMath::Vector3& podAimInput = DirectX::SimpleMath::Vector3::Zero);
    // 定義は .cpp に置く。
    struct DroneOrbit2D;
    DroneOrbit2D MakeDroneOrbit2D(const DirectX::SimpleMath::Vector3& view, const AreaMovementSettings& movement,
        float followYaw, const DirectX::SimpleMath::Vector3& podAimInput,
        const std::optional<DirectX::SimpleMath::Vector3>& aimPosition) const;
    void UpdateDroneCameraPivot(float droneYaw, bool is2D, bool isLockedOn, float deltaTime);
    bool IsDroneHoldGripActive() const;
    DirectX::SimpleMath::Matrix GetDroneHoldSwayOffset(const DirectX::SimpleMath::Matrix& world) const;
    DirectX::SimpleMath::Matrix GetDroneHoldGripShakeOffset(const DirectX::SimpleMath::Matrix& hitWorld) const;
    // 耳とスカートを、回転攻撃の傾きを含む現在の姿勢で揺らす。
    void UpdateSecondaryMotion(float deltaTime);

    // ===== 判定 =====
    // 剣・範囲・衝撃波の Collider を、このフレームの窓と姿勢から作る（LucianAttackColliders へ今の姿勢を渡す）。
    void UpdateAttackColliders();
    void UpdateHurtAndEvadeColliders();
    // 自身から相手の判定中心までの間に地形があるか。遮蔽物越しには命中させない。
    bool IsBlockedByStage(const DirectX::SimpleMath::Vector3& targetCenter) const;
    // 剣または反撃の範囲が当たった位置に命中効果を出す。direction は効果の局所 +X を向ける斬撃の向きで、剣は振りの向き、反撃は呼び出し側が決める。
    // knockbackVelocity は相手が今受けたノックバックの速度で、各発射元の inheritVelocity の割合で粒子の初速へ足す。
    // isKill はこの一撃で相手が倒れた場合で、撃破用の効果があればそちらを出す。
    void EmitSwordHitEffect(const Collider& swordCollider, const Collider& hurtCollider, const DirectX::SimpleMath::Vector3& direction,
        const DirectX::SimpleMath::Vector3& knockbackVelocity, bool isKill);

    // ===== ガード =====
    // 今、近接攻撃に触れれば弾くか。ガードの受付の間と、一度弾いた後に続けて弾ける間。
    bool CanJustParry() const;
    void OnJustParry(const CollisionEvent& event);
    // 攻撃を受けた側の体の表面に、ガードの火花を出す。
    void EmitGuardEffect(ParticleEffect* effect, const DirectX::SimpleMath::Vector3& hitDirection);

    // ===== ジャスト回避 =====
    bool IsJustEvading() const;
    bool CanCounterJustEvadeTarget(CharacterBase& enemy, bool isAirCounter) const;
    /// 軽攻撃の反撃で手前へ移れる敵。届く敵がいなければ nullptr。
    enum class EvadeTarget { LockFirst, AttackerFirst, Exact };
    CharacterBase* FindJustEvadeTarget(std::uint64_t targetId, EvadeTarget priority) const;
    bool IsEvadedAttack(ColliderId id, std::uint32_t activation) const;
    /// 生きていて AI が動いている敵のうち、Lucian を見ているか追っているものがいれば交戦中。
    bool IsEngaged() const;
    // ジャスト回避の反撃で、敵の手前へ移っている間。体と剣を隠す。
    bool IsJustEvadeWarping() const { return m_ActionController.GetActionState() == ActionState::JustEvadeWarp; }
    // 軽攻撃の反撃の移動中と、重攻撃の反撃の前半（分身が斬っている間）だけ姿を消す。分身の演出が終われば姿が戻る。
    bool IsBodyHidden() const
    {
        const ActionState state = m_ActionController.GetActionState();
        return IsJustEvadeWarping() || ((state == ActionState::JustEvadeAttack || state == ActionState::AirJustEvadeAttack) && m_PhantomSwords.IsActive());
    }
    // 反撃の判定を閉じる。isReleasingEnemies なら浮かせた敵の浮遊も解除する。
    void EndJustEvadeAttackLaunch(bool isReleasingEnemies);
    // ジャスト回避の残像を、今の位置と向きから始める。
    void StartAfterimages();

    // ===== 足跡・死亡・描画 =====
    /// 足音と粒子の名前を保持し、このフレームの移動後に処理する。dust が空なら粒子を出さない。
    void QueueFootstep(std::string_view sound, const std::string& dust);
    /// ワールド座標 position で、キャラクターの水平の向きに合わせて粒子を発射する。
    void EmitGroundDust(ParticleEffect& dust, const Vector3& position);
    void UpdateDeathPresentation(float deltaTime);
    FaceSDFDrawData GetFaceSDFDrawData(const DirectX::SimpleMath::Matrix& modelWorld) const;
    /// 本体・外輪郭・影で共通に使う、布のスカートと表情の変形済みメッシュ。
    std::vector<SkinnedMeshReplacement> GetMeshReplacements() const;

    // ===== メンバー =====
    // 宣言順の制約：m_Enemies は m_LockOn より前、m_Model・m_AnimationDefinitions・m_Playbacks は m_AnimationController より前、
    // m_Sword は m_PhantomSwords より前。

    // ----- 判定 -----
    ColliderId m_BodyColliderId = 0;
    ColliderId m_HurtColliderId = 0;
    ColliderId m_JustEvadeColliderId = 0;
    ColliderId m_JustEvadeStartColliderId = 0;
    // 剣・範囲・衝撃波の攻撃判定と命中記録。Action制御は時機（HitboxOn／HitboxOff など）だけを決めて開閉する。
    LucianAttackColliders m_AttackColliders;

    // ----- Action -----
    // Actionの調整値（再生方法・イベントを含む）と、素材・表示の定義を別々に所有する。
    LucianActionSettingsSet m_ActionSettings;
    Mode m_Mode = Mode::Normal;
    LucianActionController m_ActionController;

    // ----- ジャスト回避・無敵 -----
    LucianJustEvadeSettings m_JustEvadeSettings{};
    std::uint64_t m_LastJustEvadeActionInstanceId = 0;
    std::uint64_t m_LastCounterSoundActionId = 0;
    // ジャスト回避した攻撃。同じ判定の同じ発動からは、ジャスト回避を再び起こさず、設定により被弾もしない。交戦が終わったら消す。
    struct EvadedAttack
    {
        ColliderId Id = 0;
        std::uint32_t Activation = 0;
    };
    std::vector<EvadedAttack> m_EvadedAttacks;
    float m_JustEvadeMessageRemainingSeconds = 0.0f;
    float m_PostInvincibilityRemainingSeconds = 0.0f;
    // 一度弾いてから、追加の無敵が終わるか別のActionを始めるまで。押し直さなくても次の攻撃を弾く。
    bool m_IsParryChainActive = false;
    // 中・重の被弾の後に受撃判定を閉じる長さと、その残り時間（ゲーム時間）。
    float m_HitInvincibleSeconds = 0.0f;
    float m_HitInvincibilityRemainingSeconds = 0.0f;

    // ----- 移動入力（区画切替時の移動方向の保持） -----
    Vector3 m_LastMoveInput{};
    Vector3 m_LastMoveDirection{};
    Vector3 m_HeldMoveInput{};
    Vector3 m_HeldMoveDirection{};
    float m_DirectionHoldRemaining = 0.0f;

    // ----- ヒットストップ中の入力 -----
    // 停止中に押した操作。再開した最初の更新で使い、そこで消す。
    std::vector<InputAction> m_LatchedActions;

    // ----- ロックオン・カメラ -----
    // 同じ世界の敵。世界は Lucian より長く生きる。ロックオンの候補と交戦の判断に使う。
    const EnemyManager& m_Enemies;
    LucianLockOn m_LockOn;
    CameraLockFramingSettings m_LockFraming{};
    // 子機で上を向く時にカメラの支点を寄せる量。Camera: イベントの運鏡は CameraManager が持つ。
    LucianCameraOffsets m_CameraOffsets;
    CameraInteractionState m_CameraInteraction;

    // ----- モデル・描画 -----
    // 共有モデルより先に、モデルの骨格を参照する AnimationController を破棄する宣言順。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Texture> m_FaceSDFTexture;
    std::shared_ptr<const Texture> m_FaceMaskTexture;
    ModelAppearance m_Appearance;
    AlphaDitherParams m_AlphaDitherParams{};
    // 描画効果は assets/settings/rendering.json から適用する。
    bool m_IsFaceSDFEnabled = false;
    bool m_IsFaceCastShadowEnabled = false;
    float m_FaceShadowSampleOffset = 0.0f;
    float m_FaceOutlineScale = 1.0f;
    int m_HeadNodeIndex = -1;
    // 空中で子機を掴む手。
    int m_LeftHandNodeIndex = -1;

    // ----- Animation -----
    // AnimationController の借用元。コントローラーより長く生存する。
    LucianAnimationDefinitionSet m_AnimationDefinitions;
    // Action設定から作る、Animation状態ごとの再生方法。AnimationController の借用元。
    LucianAnimationController::PlaybackTable m_Playbacks{};
    LucianAnimationController m_AnimationController;
    SkinningPalette m_SkinningPalette;
    // スカート・耳・子機を掴んだ時の傾き。骨姿勢が確定した後に揺らす。
    LucianSecondaryMotion m_SecondaryMotion;
    // 顔の形は m_Model の頂点を借用する。
    LucianExpression m_Expression;

    // ----- 装備 -----
    // 武器は Lucian と同じ寿命を持つ。Game や共通キャラクター基底には置かない。
    LucianDrone m_Drone;
    // 0 は主役の正面、1 は画面中央を狙う。3D の非ロック時だけ動く。
    float m_DroneAimBlend = 0.0f;
    LucianSword m_Sword;

    // ----- 演出 -----
    // 剣の分身を散らす部品。どの動作からでも Begin で始められる。剣の模型と軌跡を借りる。
    LucianPhantomSwords m_PhantomSwords;
    // ジャスト回避の残像。独立した半透明オブジェクトとして世界へ登録し、寿命は動作と別に走る。
    std::shared_ptr<LucianAfterimages> m_Afterimages;
    // 子機の光線一式。Initialize の最後に作るまでは nullptr。
    std::shared_ptr<LucianDroneBeam> m_DroneBeam;
    // Actionイベントの粒子エフェクト。発射元と使用中のものを持ち、剣の更新の後に動かす。
    LucianActionEffects m_ActionEffects;
    // 剣の命中効果。設定の hitEffect が空なら作らない。
    std::unique_ptr<ParticleEffect> m_SwordHitEffect;
    std::unique_ptr<ParticleEffect> m_SwordKillHitEffect;
    std::unique_ptr<ParticleEffect> m_GuardHitEffect;
    std::unique_ptr<ParticleEffect> m_JustParryEffect;

    // ----- 足跡 -----
    struct FootstepEvent
    {
        std::string Sound;
        std::string Dust;
    };
    std::vector<FootstepEvent> m_FootstepEvents;
    std::unique_ptr<ParticleEffect> m_LandingFootEffect;
    std::unique_ptr<ParticleEffect> m_DashFootEffect;
    float m_DashFootEffectSpacing = 0.0f;
    bool m_HasGroundPushedOffThisFrame = false;
    bool m_IsRushDustActiveThisFrame = false;

    // ----- 死亡演出 -----
    LucianDeathSettings m_DeathSettings{};
    std::unique_ptr<ParticleEffect> m_DeathEffect;
    DirectX::SimpleMath::Vector3 m_DeathStartPosition{};
    float m_DeathElapsedSeconds = 0.0f;
    float m_NextDeathEmissionSeconds = 0.0f;
    float m_DeathDurationSeconds = 0.0f;
    float m_DeathOpacity = 0.0f;
    // 倒れた直後の停止が明けて、死亡演出の最初の更新で音と粒子を出す。
    bool m_IsDeathPresentationPending = false;

    // ----- 演出で出した技 -----
    // 押し続けたことにする残りの秒数（ゲーム時間）。操作できる間は使わない。
    float m_PresentationHoldRemainingSeconds = 0.0f;

    // ----- タイトル演出 -----
    bool m_IsActionPresentationActive = false;
    float m_PresentationOpacity = 1.0f;
    LucianActionController::Input m_PresentationInput;
    std::optional<ActionState> m_PresentationAction;
    Vector3 m_PresentationDirection{};
    ActionResult m_PresentationActionResult = ActionResult::Rejected;

#if defined(_DEBUG)
    FootIK::Settings m_EditorFootIKSettings{};
#endif
};
