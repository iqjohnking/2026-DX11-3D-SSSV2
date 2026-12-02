#pragma once

#include <atomic>

#include "Camera/CameraInteractionState.h"
#include "Graphics/Material/ModelAppearance.h"
#include "Object/Character/Lucian/Action/LucianActionController.h"
#include "Object/Character/Lucian/LucianLockOn.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/Lucian/Equipment/LucianDrone.h"
#include "Object/Character/Lucian/Equipment/LucianAfterimages.h"
#include "Object/Character/Lucian/Equipment/LucianSwordSlashes.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Object/Character/Lucian/Animation/LucianAnimationController.h"
#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Animation/BoneSpringChain.h"
#include "Graphics/Animation/SkirtCloth.h"
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"
#include "Object/Character/Lucian/Data/LucianCharacterData.h"
#include "Graphics/Particles/ParticleEmitter.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class SkinnedModel;
struct FaceSDFDrawData;
class Shader;

class ObjectManager;
class CollisionSystem;
class InputActions;

// Lucian 本体。資源・入力・Action制御・姿勢・装備・描画を協調する。
class LucianCharacter final : public PlayableCharacterBase
{
public:
    // 共用素材だけを先に読み、オブジェクトや発射元は作らない。
    static bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    const LucianActionSettingsSet& GetActionSettings() const { return m_ActionSettings; }
    // 無効な値は反映しない。読み込み済みの素材ファイルを変える場合は再初期化が必要。
    bool SetActionSettings(const LucianActionSettingsSet& actionSettingsSet);
    const LucianAnimationDefinitionSet& GetAnimationDefinitions() const { return m_AnimationDefinitions; }
    bool SetAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions);
    // モードは行動・Animationから独立し、刀の位置と接地時の待機を決める。
    enum class Mode { Normal, Combat };
    bool IsCombatModeActive() const { return m_Mode == Mode::Combat; }
    void SetMode(Mode mode);

    // 移動意図と排他的な行動を分ける。未実装の行動は状態を変更しない。
    using ActionState = LucianActionController::ActionState;
    using ActionResult = LucianActionController::StartResult;
    ActionState GetActionState() const { return m_ActionController.GetActionState(); }
    void GetActionHints(std::vector<ActionHint>& outHints) const override;
    bool IsJustEvadeMessageVisible() const override { return m_JustEvadeMessageRemainingSeconds > 0.0f; }
    float GetGameTimeScale() const override
    {
        if (m_ActionController.IsSlowMotionActive())
        {
            return m_JustEvadeSettings.SlowTimeScale;
        }
        return 1.0f;
    }
    // 素材のある行動を開始し、条件を満たさない要求では状態を変更しない。
    ActionResult TryStartAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction);
    // タイトル演出の入力だけを既存 Action へ渡す。物理・姿勢の更新も共用する。
    ActionResult UpdateActionPresentation(const LucianActionController::Input& input,
        std::optional<ActionState> action, const Vector3& direction, float deltaTime);
    void ResetActionPresentation(const Transform& transform);
    bool IsActionPresentationActive() const { return m_IsActionPresentationActive; }
    void SetPresentationOpacity(float opacity) { m_PresentationOpacity = std::clamp(opacity, 0.0f, 1.0f); }
    ActionResult TryInteract();
    ActionResult TryToggleLockOn();
    ActionResult TryChangeLockOnTarget(const DirectX::SimpleMath::Vector2& switchDirection);
    // 対象の所有権は持たず、毎フレーム所属シーンから再検索する。
    std::uint64_t GetLockOnTargetId() const override { return m_LockOn.GetTargetId(); }
    // カメラと子機は同じ受撃判定の中心を使う。失効した対象は返さない。
    std::optional<DirectX::SimpleMath::Vector3> GetLockOnTargetPosition() const override;
    DirectX::SimpleMath::Vector3 GetCameraPivotOffset() const override { return m_CameraPivotOffset; }
    CameraShotOffset GetCameraShotOffset() const override;
    std::optional<DirectX::SimpleMath::Vector3> GetLockOnCandidatePosition() const override;
    const CameraLockFramingSettings& GetCameraLockFramingSettings() const override
    { return m_LockFraming; }
    void ApplyRenderingSettings(const LucianRenderingSettings& settings);
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    // 持っている剣とドローンの外輪郭。値は rendering.json の class ごとの設定から渡される。
    void SetEquipmentOutlines(const OutlineSettings& sword, const OutlineSettings& drone)
    {
        m_Sword.SetOutline(sword);
        m_Drone.SetOutline(drone);
    }
    bool IsFaceSDFEnabled() const { return m_IsFaceSDFEnabled; }
    void SetFaceSDFEnabled(bool isEnabled) { m_IsFaceSDFEnabled = isEnabled; }
#if defined(_DEBUG)
    LucianAfterimages* GetAfterimages() { return m_Afterimages.get(); }
    // 現在の設定を編集稿の初期値に使う。
    LucianRenderingSettings GetRenderingSettings() const;
    const CameraInteractionSettings& GetDroneProjectileCameraInteraction() const { return m_Drone.GetProjectileCameraInteraction(); }
    void SetDroneProjectileCameraInteraction(const CameraInteractionSettings& settings) { m_Drone.SetProjectileCameraInteraction(settings); }
    bool IsDroneHoverEnabled() const { return m_Drone.IsHoverEnabled(); }
    void SetDroneHoverEnabled(bool isEnabled) { m_Drone.SetHoverEnabled(isEnabled); }
    // スカートと耳の揺れ。調整値だけを差し替え、布と骨の構成は作り直さない。
    const LucianSkirtSettings& GetSkirtSettings() const { return m_SkirtSettings; }
    void SetSkirtSettings(const LucianSkirtSettings& settings)
    {
        m_SkirtSettings = settings;
        m_SkirtCloth.SetSettings(settings.Cloth);
        for (BoneSpringChain& strip : m_SkirtSprings)
        {
            strip.SetSettings(settings.Spring);
        }
    }
    const BoneSpringSettings& GetEarSpringSettings() const { return m_EarSprings[0].GetSettings(); }
    void SetEarSpringSettings(const BoneSpringSettings& settings)
    {
        for (BoneSpringChain& ear : m_EarSprings)
        {
            ear.SetSettings(settings);
        }
    }
    bool IsSkirtBoneSpringEnabled() const { return m_IsSkirtBoneSpringEnabled; }
    // 編集中の運鏡をすぐ試す。Action は始めないので、今の Action が終われば一緒に退出する。
    void PreviewCameraShot(const LucianCameraShotSettings& shot) { StartCameraShot(shot); }
#endif
    AlphaDitherParams& GetAlphaDitherParams() { return m_AlphaDitherParams; }
    const AlphaDitherParams& GetAlphaDitherParams() const { return m_AlphaDitherParams; }
    LucianAnimationController& GetAnimationController() { return m_AnimationController; }
    const LucianAnimationController& GetAnimationController() const { return m_AnimationController; }
    // objects は Game の世界管理。Lucian が破棄されるまで有効でなければならない。
    LucianCharacter(ObjectManager& objects, CollisionSystem& collision);
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) override;
    void Update(float deltaTime) override;
    void UpdateFrame(float gameDeltaTime, float realDeltaTime) override;
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged) override;
    void ApplyPlayerPreferences(const PlayerPreferencesData& preferences) override;
    bool CanBeginVictory(const VictorySettings& settings) const override;
    bool BeginVictory(const VictorySettings& settings) override;
    void UpdateVictory(float deltaTime) override;
    bool IsVictoryFinished() const override { return m_AnimationController.IsFinished(); }
    void FinishVictory() override { m_AnimationController.FinishVictory(); }
    bool IsDeathPresentationFinished() const override { return GetHealth() <= 0 && m_DeathOpacity <= 0.0f; }
    void Draw() override;
    void DrawShadow() override;
    bool IsShadowCaster() const override { return IsAlive(); }
    // 歩き・小走り・走りの足跡は、足音の Action イベントと同じ瞬間に押す。
    bool IsFootstepTimed() const override { return true; }
    bool IsSlideFootprintAction() const override { return GetActionState() == ActionState::SpinAttack; }
    // 主役は距離フェードだけを使う。避障と遮蔽の対象にはならない（場面の読み込みで禁止している）。
    CameraInteractionState* GetCameraInteractionState() override { return &m_CameraInteraction; }
#if defined(_DEBUG)
    // 必要な資源を先に用意し、成功後だけAction・素材定義をまとめて切り替える。
    bool ApplyEditorSettings(const LucianActionSettingsSet& actionSettingsSet,
        const LucianAnimationDefinitionSet& animationDefinitions, std::string& error);
    bool StartAnimationPreview(LucianAnimationState fromAnimation);
    void StopAnimationPreview();
#endif
    // 衝突処理の後に読む。次の Update でイベント一覧を更新する。
    void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const override;
    void OnTriggerEnter(const CollisionEvent& event) override;
    void OnTriggerStay(const CollisionEvent& event) override { OnTriggerEnter(event); }
    void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider) override;

protected:
    void OnBodyPushed() override;
    void OnDeath() override;
    void ApplyHitReaction(const HitInfo& hit, bool isSurvived) override;

private:
    friend class LucianActionController;
    LucianActionController::Input ReadActionInput(const InputActions* input, const DirectX::SimpleMath::Vector3& moveInput) const;
    // ===== 移動入力 =====
    // 移動スティックの値を、区画の移動方式とカメラに合わせたワールド方向へ変える。
    Vector3 GetMoveDirection(const Vector3& moveInput) const;
    Vector3 BuildMoveDirection(const Vector3& moveInput) const;
    // 区画の切替でカメラ基準の方向が変わっても、スティックを大きく変えるまで元の移動方向を保つ。
    void UpdateAreaMovementInput(const Vector3& moveInput, float deltaTime);
    // 方向保持は歩行だけに使い、攻撃・回避の新しい方向入力は置き換えない。
    Vector3 GetLocomotionMoveDirection(const Vector3& inputDirection) const;
    void UpdateIndependentInput(float deltaTime);
    void UpdateLockOn();
    // podAimInput は 2D 区画で子機の向きを決めるスティックの値。入力を受けない更新では 0。
    void UpdateWeapons(float deltaTime, const DirectX::SimpleMath::Vector3& podAimInput = DirectX::SimpleMath::Vector3::Zero);
    void UpdateDroneCameraPivot(float droneYaw, bool is2D, bool isLockedOn, float deltaTime);
    // Camera: イベントの運鏡。新しい運鏡は今の重みから入り直し、Action の終了で退出を始める。
    enum class CameraShotRelease { All, ExceptRun, RunOnly };
    void StartCameraShot(const LucianCameraShotSettings& shot, bool isHeldThroughRun = false);
    void ReleaseCameraShot(CameraShotRelease release);
    void UpdateCameraShot(float deltaTime);
    bool IsPodHoldGripActive() const;
    void UpdatePodHoldSway(const Vector3& velocityBeforeMovement, float deltaTime);
    DirectX::SimpleMath::Matrix GetPodHoldSwayOffset(const DirectX::SimpleMath::Matrix& world) const;
    DirectX::SimpleMath::Matrix GetPodHoldGripShakeOffset(const DirectX::SimpleMath::Matrix& hitWorld) const;
    void UpdateSkirt(float deltaTime);
    void ResetSkirtMotion();
    void UpdateEarSprings(float deltaTime);
    // ===== 攻撃判定窓 =====
    // 剣・範囲の攻撃判定はすべてこの窓で開閉する。Action制御は時機だけを決め、次の三つだけを呼ぶ。
    // 判定の形は LucianActionTable の AttackShape、窓の時機は HitboxOn／HitboxOff のイベントが決める。
    void OpenAttackWindow(const LucianActionSettings& settings);
    // HitboxOff。このフレームの判定と軌跡は残す。
    void EndAttackWindow() { m_AttackWindow.IsOpen = false; }
    // 中断・着地・Actionの切替。窓と攻撃の Collider をすべて即座に閉じる。
    void CloseAttackColliders();
    // 剣・範囲・着地爆発の Collider を、このフレームの窓と姿勢から作る。
    void UpdateAttackColliders();
    bool IsJustEvading() const;
    void UpdateCombatColliders();
    // 反撃の前半（分身が斬っている間）だけ姿を消す。分身の演出が終われば姿が戻る。
    bool IsHiddenByJustEvadeAttack() const
    {
        return m_ActionController.GetActionState() == ActionState::JustEvadeAttack && m_SwordSlashes.IsActive();
    }
    void BeginJustEvadeAttackLaunch();
    void EndJustEvadeAttackLaunch(bool isReleasingEnemies);
    void UpdateAttackAreaCollider(const AttackSettings& attack);
    // 精密回避の残像を、今の位置と向きから始める。
    void StartAfterimages();
    // 着地爆発は同じ相手へ一度だけ当てる。前の攻撃の命中記録は引き継がない。
    void FireShockwave()
    {
        m_MeleeHitObjectIds.clear();
        m_IsShockwavePending = true;
    }
    void UpdateShockwaveCollider();
    // 自身から相手の判定中心までの間に地形があるか。遮蔽物越しには命中させない。
    bool IsBlockedByStage(const DirectX::SimpleMath::Vector3& targetCenter) const;
    // 剣または反撃の範囲が当たった位置に命中効果を出す。direction は効果の局所 +X を向ける斬撃の向きで、剣は振りの向き、反撃は呼び出し側が決める。
    // knockbackVelocity は相手が今受けたノックバックの速度で、各層の inheritVelocity の割合で粒子の初速へ足す。
    void EmitSwordHitEffect(const Collider& swordCollider, const Collider& hurtCollider, const DirectX::SimpleMath::Vector3& direction,
        const DirectX::SimpleMath::Vector3& knockbackVelocity);
    void UpdateEventEffects(float deltaTime);
    void StopEventEffects();
    void UpdateSelfDestructInput(bool isHeld, bool isReleased, float deltaTime);
    void UpdateDeathPresentation(float deltaTime);
    FaceSDFDrawData GetFaceSDFDrawData(const DirectX::SimpleMath::Matrix& modelWorld) const;
    CameraInteractionState m_CameraInteraction;
    ModelAppearance m_Appearance;
    // 世界は所有しない。弾の登録と攻撃対象の再検索に使う。
    ObjectManager& m_Objects;
    CollisionSystem& m_Collision;
    ColliderId m_BodyColliderId = 0;
    ColliderId m_HurtColliderId = 0;
    ColliderId m_JustEvadeColliderId = 0;
    // 回転攻撃と反撃で共用する範囲判定。
    ColliderId m_AttackAreaColliderId = 0;
    // 空中重攻撃の着地爆発の範囲判定。Shockwave イベントの次の判定更新で、一フレームだけ開く。
    ColliderId m_ShockwaveColliderId = 0;
    bool m_IsShockwavePending = false;
    LucianAirHeavyShockwaveSettings m_ShockwaveSettings{};
    // 範囲判定の働き。Launch は捕まえた敵を浮かせるだけ、Damage は攻撃を与える。
    enum class AttackAreaMode { Launch, Damage };
    struct AttackWindow
    {
        LucianActionTable::LucianAttackShape Shape = LucianActionTable::LucianAttackShape::None;
        AttackAreaMode AreaMode = AttackAreaMode::Damage;
        float SwordRadius = 0.0f;
        HitStrength Strength = HitStrength::None;
        bool IsOpen = false;
        // 一フレームで開閉した窓も、そのフレームの衝突判定と軌跡へ渡す。
        bool IsPassedThisFrame = false;
        bool IsActive() const { return IsOpen || IsPassedThisFrame; }
    };
    AttackWindow m_AttackWindow;
    // 反撃の Launch で浮かせた敵。中断時に浮遊を解除する。
    std::vector<std::uint64_t> m_JustEvadeLiftedIds;
    // 敵を上昇させた後に、その高さで浮かせたままにする秒数。
    LucianJustEvadeSettings m_JustEvadeSettings{};
    std::uint64_t m_LastJustEvadeActionInstanceId = 0;
    float m_JustEvadeMessageRemainingSeconds = 0.0f;
    float m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    // 区画切替時の移動方向の保持。
    Vector3 m_LastMoveInput{};
    Vector3 m_LastMoveDirection{};
    Vector3 m_HeldMoveInput{};
    Vector3 m_HeldMoveDirection{};
    float m_DirectionHoldRemaining = 0.0f;
    ColliderId m_SwordColliderId = 0;
    // 命中したオブジェクト Id を記録し、同じ攻撃での連続命中を防ぐ。
    std::uint64_t m_MeleeActionInstanceId = 0;
    std::vector<std::uint64_t> m_MeleeHitObjectIds;
    // Actionの調整値（再生方法・イベントを含む）と、素材・表示の定義を別々に所有する。
    LucianActionSettingsSet m_ActionSettings;
    LucianDeathSettings m_DeathSettings{};
    std::unique_ptr<ParticleEmitter> m_DeathEmitter;
    // 剣の命中効果。設定の hitEffect が空なら作らない。
    std::unique_ptr<ParticleEmitter> m_SwordHitEmitter;
    DirectX::SimpleMath::Vector3 m_DeathStartPosition{};
    float m_DeathElapsedSeconds = 0.0f;
    float m_NextDeathEmissionSeconds = 0.0f;
    float m_DeathDurationSeconds = 0.0f;
    float m_DeathOpacity = 0.0f;
    // AnimationController の借用元。コントローラーより長く生存する。
    LucianAnimationDefinitionSet m_AnimationDefinitions;
    // Action設定から作る、Animation状態ごとの再生方法。AnimationController の借用元。
    LucianAnimationController::PlaybackTable m_Playbacks{};
    bool m_IsActionPresentationActive = false;
    float m_PresentationOpacity = 1.0f;
    LucianActionController::Input m_PresentationInput;
    std::optional<ActionState> m_PresentationAction;
    Vector3 m_PresentationDirection{};
    ActionResult m_PresentationActionResult = ActionResult::Rejected;
    Mode m_Mode = Mode::Normal;
    LucianActionController m_ActionController;
    LucianLockOn m_LockOn;
    CameraLockFramingSettings m_LockFraming{};
    // 共有モデルより先に、モデルの骨格を参照する AnimationController を破棄する宣言順。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Texture> m_FaceSDFTexture;
    std::shared_ptr<const Texture> m_FaceMaskTexture;
    // 描画効果は assets/settings/rendering.json から適用する。
    bool m_IsFaceSDFEnabled = false;
    bool m_IsFaceCastShadowEnabled = false;
    float m_FaceShadowSampleOffset = 0.0f;
    int m_HeadNodeIndex = -1;
    // 空中で子機を掴む手。
    int m_LeftHandNodeIndex = -1;
    LucianPodHoldSwaySettings m_PodHoldSwaySettings{};
    Vector3 m_PodHoldSwayImpulse{};
    Vector3 m_PodHoldSway{};
    AlphaDitherParams m_AlphaDitherParams{};
    LucianAnimationController m_AnimationController;
    SkinningPalette m_SkinningPalette;
    // 共有モデルは変更せず、各 Lucian がスカートの粒子と更新用 GPU メッシュを持つ。
    SkirtCloth m_SkirtCloth;
    // スカートの左右 4 本ずつの骨の揺れ。布と同時には使わない。
    std::array<BoneSpringChain, 8> m_SkirtSprings;
    LucianSkirtSettings m_SkirtSettings{};
    bool m_IsSkirtBoneSpringEnabled = false;
    std::size_t m_SkirtMeshIndex = 0;
    // 左右それぞれ、股・膝・足首のノード番号。
    std::array<int, 6> m_SkirtLegNodeIndices{{-1, -1, -1, -1, -1, -1}};
    // 左右の耳の揺れ。各 Lucian が揺れの状態を持つ。
    std::array<BoneSpringChain, 2> m_EarSprings;
    // 武器は Lucian と同じ寿命を持つ。Game や共通キャラクター基底には置かない。
    LucianDrone m_Drone;
    // 0 は主役の正面、1 は画面中央を狙う。3D の非ロック時だけ動く。
    float m_DroneAimBlend = 0.0f;
    // 上を向くときにカメラの支点を子機へ寄せる量（0 から 1、ゆっくり追う）と、その結果のずらし。
    float m_DroneCameraBlend = 0.0f;
    DirectX::SimpleMath::Vector3 m_CameraPivotOffset = DirectX::SimpleMath::Vector3::Zero;
    // 再生中の運鏡（設定の写し）。区間は入る（維持を含む）か退出のどちらかで、経過秒はその区間の始めから数える。
    // 同じフレームに始まった運鏡は同時に働き、効果を足し合わせる。別のフレームで始まった運鏡は前のものを置き換える。
    struct ActiveCameraShot
    {
        LucianCameraShotSettings Settings;
        bool IsHeldThroughRun = false;
        bool IsReleased = false;
        float Seconds = 0.0f;
        float StartWeight = 0.0f;
        float Weight = 0.0f;
    };
    std::vector<ActiveCameraShot> m_CameraShots;
    // 運鏡を始めた最後のフレーム番号と、そのとき置き換えた運鏡から引き継いだ重み。
    std::uint64_t m_CameraShotFrame = 0;
    std::uint64_t m_CameraFrame = 0;
    float m_CameraShotCarryWeight = 0.0f;
    LucianSword m_Sword;
    // 剣の分身を散らす部品。どの動作からでも Begin で始められる。剣の模型と軌跡を借りる。
    LucianSwordSlashes m_SwordSlashes;
    // 精密回避の残像。独立した半透明オブジェクトとして世界へ登録し、寿命は動作と別に走る。
    std::shared_ptr<LucianAfterimages> m_Afterimages;
    // Actionイベントが使う粒子エフェクトの発射元。エフェクト名ごとに、一つのActionで同時に使う数だけ Initialize で作る。
    using EventEffectEmitters = std::map<std::string, std::vector<std::unique_ptr<ParticleEmitter>>>;
    static bool BuildEventEffectEmitters(const LucianActionSettingsSet& actionSettingsSet, EventEffectEmitters& outEmitters, std::string& error);
    EventEffectEmitters m_EventEffectEmitters;
#if defined(_DEBUG)
    FootIK::Settings m_EditorFootIKSettings{};
#endif
    // 使用中の効果（循環・一回きりとも）。毎フレーム位置を合わせ、所有するAction・Phaseが終わったら止めて外す。発射元は上の集合が所有する。
    struct ActiveEventEffect
    {
        ParticleEmitter* Emitter = nullptr;
        DirectX::SimpleMath::Vector3 Offset{};
        std::uint64_t ActionSerial = 0;
        std::uint64_t PhaseSerial = 0;
        LucianEffectAttach Attach = LucianEffectAttach::Character;
        float LingerSeconds = 0.0f;
        // 所有する Phase が終わってからの経過（ゲーム時間）。LingerSeconds に達したら止める。
        float ExpiredSeconds = 0.0f;
    };
    std::vector<ActiveEventEffect> m_ActiveEventEffects;
};
