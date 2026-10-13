#pragma once

#include "ModelAppearance.h"
#include <optional>

#include "PlayableCharacterBase.h"
#include "LucianDrone.h"
#include "LucianSword.h"
#include "LucianAnimationController.h"
#include "SkinningPalette.h"
#include "SkinnedModel.h"
#include "Shader.h"
#include "SceneLightingSettings.h"

class GameObjectCollection;
class CollisionSystem;

// Lucian 本体。操作と行動の判断を担当し、専用の武器を直接所有する。
class LucianCharacter final : public PlayableCharacterBase
{
public:
    const LucianActions& GetActions() const { return m_Actions; }
    // 無効な値は反映しない。読み込み済みの素材ファイルを変える場合は再初期化が必要。
    bool SetActions(const LucianActions& actions);
    // モードは行動・アニメーションから独立し、刀の位置と接地時の待機を決める。
    enum class Mode { Normal, Combat };
    Mode GetMode() const { return m_Mode; }
    bool IsCombatModeActive() const { return m_Mode == Mode::Combat; }
    void SetMode(Mode mode);

    // 移動意図と排他的な行動を分ける。未実装の行動は状態を変更しない。
    enum class ActionState
    {
        Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
        AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC,
        HeavyAttackCharge, HeavyAttack, JumpStart, Airborne, Landing, DoubleJump,
        PodGrab, PodHold, PodRelease, SelfDestruct, Dead,
    };
    enum class ActionResult { Rejected, NotImplemented, Started };
    ActionState GetActionState() const { return m_ActionState; }
    // 素材のある行動を開始し、条件を満たさない要求では状態を変更しない。
    ActionResult TryStartAction(ActionState action, const DirectX::SimpleMath::Vector3& direction);
    ActionResult TryInteract();
    ActionResult TryToggleLockOn();
    ActionResult TryChangeLockOnTarget(bool next);
    // 対象の所有権は持たず、毎フレーム所属シーンから再検索する。
    std::uint64_t GetLockOnTargetId() const { return m_LockOnTargetId; }
    ModelAppearance& GetModelAppearance() { return m_Appearance; }
    const ModelAppearance& GetModelAppearance() const { return m_Appearance; }
    static constexpr bool kDefaultFaceSDFEnabled = true;
    static constexpr AlphaDitherParams GetDefaultAlphaDitherParams()
    {
        return {0.0f, 1.05f, 50.0f, 55.0f, 4.0f};
    }
    bool IsFaceSDFEnabled() const { return m_FaceSDFEnabled; }
    void SetFaceSDFEnabled(bool enabled) { m_FaceSDFEnabled = enabled; }
    void ResetShaderSettings()
    {
        m_FaceSDFEnabled = kDefaultFaceSDFEnabled;
        m_AlphaDitherParams = GetDefaultAlphaDitherParams();
    }
    AlphaDitherParams& GetAlphaDitherParams() { return m_AlphaDitherParams; }
    const AlphaDitherParams& GetAlphaDitherParams() const { return m_AlphaDitherParams; }
    LucianAnimationController& GetAnimationController() { return m_Animation; }
    const LucianAnimationController& GetAnimationController() const { return m_Animation; }
    // objects は所属シーンの集合。Lucian が破棄されるまで有効でなければならない。
    LucianCharacter(int maxHealth, GameObjectCollection& objects, CollisionSystem& collision);
    bool Initialize(std::string& error);
    void SetTransform(const Transform& transform) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void DrawShadow() override;
    bool CastsShadow() const override { return IsAlive(); }
    void FireDrone();
    void AttackWithSword();
    void OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) override;

protected:
    void OnDeath() override;
    void OnDamaged() override;

private:
    // 移動と通常状態の更新だけで共有する、そのフレームの入力。
    struct LocomotionInput
    {
        DirectX::SimpleMath::Vector3 Direction;
        bool Moving;
        bool Walk;
        bool Run;
        bool MovementLocked;
        bool JumpRequested;
    };
    enum class BufferPriority { Jump, Attack, Dodge };
    struct BufferedAction
    {
        ActionState Target;
        DirectX::SimpleMath::Vector3 Direction;
        // nullopt は連段門檻か行動の解除まで保持し、秒数では失効しない。
        std::optional<float> RemainingSeconds;
        BufferPriority Priority;
    };
    bool BeginAction(ActionState action, const DirectX::SimpleMath::Vector3& direction);
    void FinishAction();
    void QueueAttackInput(const DirectX::SimpleMath::Vector3& direction);
    void QueueBufferedAction(ActionState target, const DirectX::SimpleMath::Vector3& direction);
    bool TryConsumeBufferedAction();
    bool IsMovementLocked() const;
    float GetActionPlaybackSeconds() const;
    const LucianActionSettings* GetAttackMovementSettings() const;
    bool IsAttackComboReady() const;
    void UpdateActionInput(float deltaTime);
    void UpdateActionState(float deltaTime);
    bool UpdateAttackSequence();
    void UpdateLocomotion(float deltaTime, const StageCollisionData& stageCollision, float attackMoveDistance);
    void ApplyMovement(float deltaTime, const StageCollisionData& stageCollision,
        const LocomotionInput& locomotionInput, float attackMoveDistance);
    void UpdateLocomotionState(float deltaTime, const LocomotionInput& locomotionInput);
    void UpdateWeapons(float deltaTime);
    void UpdateSwordCollider();
    void UpdateAnimationEvents();
    void UpdateSelfDestructInput(bool held, bool released, float deltaTime);
    void UpdateDeathPresentation(float deltaTime);
    void BindFaceSDF();
    ModelAppearance m_Appearance;
    // 集合の所有権は持たない。発射した弾の登録先としてだけ利用する。
    GameObjectCollection& m_Objects;
    CollisionSystem& m_Collision;
    ColliderId m_BodyColliderId = 0;
    ColliderId m_SwordColliderId = 0;
    // AnimationController はこのデータを借用するので、先に宣言して寿命を保つ。
    LucianActions m_Actions;
    Mode m_Mode = Mode::Normal;
    float m_CombatIdleSeconds = 0.0f;
    ActionState m_ActionState = ActionState::Locomotion;
    std::optional<BufferedAction> m_BufferedAction;
    float m_ActionElapsedSeconds = 0.0f;
    DirectX::SimpleMath::Vector3 m_DashDirection = DirectX::SimpleMath::Vector3::Zero;
    bool m_CanContinueDashAsRun = false;
    DirectX::SimpleMath::Vector3 m_AttackMoveDirection = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_PreviousRunDirection = DirectX::SimpleMath::Vector3::Zero;
    float m_RunDirectionMemorySeconds = 0.0f;
    float m_ActionStartYaw = 0.0f;
    float m_AttackTurnStartYaw = 0.0f;
    float m_AttackTurnTargetYaw = 0.0f;
    float m_AttackTurnProgress = 1.0f;
    std::uint64_t m_LockOnTargetId = 0;
    // 共有モデルより先に、モデルの骨格を参照する AnimationController を破棄する宣言順。
    std::shared_ptr<const SkinnedModel> m_Model;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Texture> m_AreaMaskTexture;
    std::shared_ptr<const Texture> m_FaceSDFTexture;
    bool m_FaceSDFEnabled = kDefaultFaceSDFEnabled;
    int m_HeadNodeIndex = -1;
    // V1 Lucian の近距離・遠距離フェード。
    AlphaDitherParams m_AlphaDitherParams = GetDefaultAlphaDitherParams();
    LucianAnimationController m_Animation;
    SkinningPalette m_SkinningPalette;
    // 武器は Lucian と同じ寿命を持つ。Game や共通キャラクター基底には置かない。
    LucianDrone m_Drone;
    LucianSword m_Sword;
};
