#pragma once

#include <optional>
#include <SimpleMath.h>
#include "LucianActionSettings.h"
#include "AnimationPlaybackEvent.h"

class LucianCharacter;
struct StageCollisionData;

// Lucian 専用の動作規則・先行入力・実行状態を所有する。
class LucianActionController final
{
public:
    using State = LucianActionState;
    enum class Result { Rejected, NotImplemented, Started, Pending };
    struct Input
    {
        DirectX::SimpleMath::Vector3 Direction{};
        bool Walk = false;
        bool Run = false;
        bool DashPressed = false;
        bool JumpPressed = false;
        bool JumpHeld = false;
        bool AttackPressed = false;
        bool HeavyAttackPressed = false;
        bool HeavyAttackReleased = false;
        bool PodReleasePressed = false;
    };

    explicit LucianActionController(LucianCharacter& character) : m_Character(character) {}
    State GetState() const { return m_State; }

    // 毎フレームの入力と更新。並行操作は両者の間で実行する。
    void HandleInput(const Input& input, float deltaTime);
    void Update(const Input& input, const StageCollisionData& collision, float deltaTime);

    // 外部からの動作要求と取消。
    Result TryStart(State action, const DirectX::SimpleMath::Vector3& direction);
    void RequestAttack(const DirectX::SimpleMath::Vector3& direction);
    void Cancel();
    void ClearBufferedInput();
    void ResetCombatIdleTime() { m_CombatIdleSeconds = 0.0f; }

    // 死亡と正式なアニメーションイベントの通知。
    void OnDeath();
    void OnAnimationEvent(const AnimationPlaybackEvent& event);

private:
    static bool IsDash(State state) { return state == State::DashForward || state == State::DashBackward; }
    static bool IsRecovery(State state) { return state == State::AttackARecovery || state == State::AttackBRecovery; }
    static bool IsHeavyAttack(State state) { return state == State::HeavyAttack || state == State::AirHeavyAttack; }
    static bool IsAttack(State state) { return state == State::AttackA || state == State::AttackB || state == State::AttackC || IsHeavyAttack(state); }
    static bool IsExclusive(State state) { return IsDash(state) || IsRecovery(state) || IsAttack(state) || state == State::RunTurn180; }
    enum class StartPriority { Completion, Attack, Turn, Dodge };
    static StartPriority GetStartPriority(State state);
    enum class BufferPriority { Jump, Attack, Dodge };
    struct BufferedAction
    {
        State Target;
        DirectX::SimpleMath::Vector3 Direction;
        // nullopt は連段接続まで保持する入力。秒数では失効させない。
        std::optional<float> RemainingSeconds;
        BufferPriority Priority;
    };
    struct PendingAction
    {
        State Source;
        State Target;
        DirectX::SimpleMath::Vector3 Direction;
        bool RequiresInput;
    };
    struct MovementInput
    {
        DirectX::SimpleMath::Vector3 Direction;
        bool Moving;
        bool Walk;
        bool Run;
        bool MovementLocked;
        bool JumpRequested;
    };

    // 動作の開始・終了・表示切替。
    bool CanTransition(State target, const DirectX::SimpleMath::Vector3& direction, bool buffered = false) const;
    bool BeginAction(State action, const DirectX::SimpleMath::Vector3& direction, bool requiresInput = true);
    void StartActionExecution(State action, const DirectX::SimpleMath::Vector3& direction);
    void UpdateCompletion(const Input& input);
    void FinishAction();
    void ExitCurrentAction();
    void UpdateEarlyTransition(const Input& input);

    // 先行入力と開始待ち。
    void QueueBufferedAction(State target, const DirectX::SimpleMath::Vector3& direction);
    bool TryConsumeBufferedAction();
    void UpdatePendingAction();
    void CancelPendingAction();
    std::optional<State> ResolveAttackTarget() const;

    // 状態と時間の問い合わせ。
    const LucianActionSettings* GetCurrentAttackSettings() const;
    bool IsAttackComboReady() const;
    bool IsMovementLocked() const;
    float GetActionElapsedSeconds() const;
    float GetActionDurationSeconds() const;

    // 歩行・旋回・閃避。実装は動作別 cpp に置く。
    void ApplyMovement(
        float deltaTime,
        const StageCollisionData& collision,
        const MovementInput& input,
        float attackMoveSpeed);
    void UpdateLocomotionState(float deltaTime, const MovementInput& input);
    bool CanStartRunTurn(const DirectX::SimpleMath::Vector3& direction) const;
    DirectX::SimpleMath::Vector3 UpdateRunTurnVelocity(
        const DirectX::SimpleMath::Vector3& translation,
        float yaw,
        float deltaTime);
    void UpdateRunTurnCompletion();
    void EnterDash(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateDashVelocity(float deltaTime);
    void UpdateDashCompletion(const Input& input);

    // 攻撃と判定イベント。実装は動作別 cpp に置く。
    bool CanStartAttackA() const;
    bool CanStartAttackB() const;
    bool CanStartAttackC() const;
    void EnterAttackA();
    void EnterAttackB(const DirectX::SimpleMath::Vector3& direction);
    void EnterSwordAttack(const DirectX::SimpleMath::Vector3& direction);
    Result TryStartHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    Result TryStartAirHeavyAttack(const DirectX::SimpleMath::Vector3& direction);
    void UpdateHeavyAttack();
    void UpdateAirHeavyAttack(float deltaTime);
    void ApplyAirHeavyAttackMovement(const StageCollisionData& collision, float deltaTime);
    void MaintainAirHeavyAttackHitbox();
    DirectX::SimpleMath::Vector3 UpdateAttackVelocity(float speed, float deltaTime);
    void UpdateAttackA();
    void UpdateAttackARecovery(const Input& input);
    void UpdateAttackB();
    void UpdateAttackBRecovery(const Input& input);
    void UpdateAttackC();
    void HandleAttackAEvent(const AnimationPlaybackEvent& event);
    void HandleAttackBEvent(const AnimationPlaybackEvent& event);
    void HandleAttackCEvent(const AnimationPlaybackEvent& event);
    void HandleHeavyAttackEvent(const AnimationPlaybackEvent& event);
    void HandleAirHeavyAttackEvent(const AnimationPlaybackEvent& event);
    void HandleSwordAttackEvent(const AnimationPlaybackEvent& event, const LucianActionSettings& settings);
    void RestoreAttackHitboxWindow();

    // キャラクターと同じ寿命のメンバー。資源・物理・装備の所有権は移さない。
    LucianCharacter& m_Character;
    State m_State = State::Locomotion;
    std::optional<BufferedAction> m_BufferedAction;
    std::optional<PendingAction> m_PendingAction;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    float m_CombatIdleSeconds = 0.0f;
    float m_ActionElapsedSeconds = 0.0f;
    float m_AirHeavyAttackAirborneSeconds = 0.0f;
    DirectX::SimpleMath::Vector3 m_DashDirection{};
    // Run 意図は動作とは独立。停止・Walk・攻撃開始で解除する。
    bool m_IsRunning = false;
    bool m_DashCanStartRun = false;
    bool m_WalkRequested = false;
    bool m_HasMoveInput = false;
    DirectX::SimpleMath::Vector3 m_PreviousMoveDirection{};
    float m_LastTurnSign = 1.0f;
    DirectX::SimpleMath::Vector3 m_AttackMoveDirection{};
    DirectX::SimpleMath::Vector3 m_PreviousRunDirection{};
    float m_RunDirectionMemorySeconds = 0.0f;
    float m_ActionStartYaw = 0.0f;
    float m_AttackTurnStartYaw = 0.0f;
    float m_AttackTurnTargetYaw = 0.0f;
    float m_AttackTurnProgress = 1.0f;
    // 接地するまで空中ジャンプは一回。要求と物理の適用を同じ更新内で処理する。
    bool m_HasUsedDoubleJump = false;
    bool m_DoubleJumpRequested = false;
};
