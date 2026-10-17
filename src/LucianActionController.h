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
    void ClearBufferedInput();
    void Cancel();
    void ResetCombatIdleTime() { m_CombatIdleSeconds = 0.0f; }
    void OnDeath();
    Result TryStart(State action, const DirectX::SimpleMath::Vector3& direction);
    void RequestAttack(const DirectX::SimpleMath::Vector3& direction);
    // 入力処理と移動を分け、間にキャラクター側の並行操作を実行する。
    void HandleInput(const Input& input, float deltaTime);
    void Update(const Input& input, const StageCollisionData& collision, float deltaTime);
    void OnAnimationEvent(const AnimationPlaybackEvent& event);

private:
    static bool IsDash(State state) { return state == State::DashForward || state == State::DashBackward; }
    static bool IsRecovery(State state) { return state == State::AttackARecovery || state == State::AttackBRecovery; }
    static bool IsAttack(State state) { return state == State::AttackA || state == State::AttackB || state == State::AttackC; }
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

    bool CanStartRunTurn(const DirectX::SimpleMath::Vector3& direction) const;
    bool CanTransition(State target, const DirectX::SimpleMath::Vector3& direction, bool buffered = false) const;
    std::optional<State> ResolveAttackTarget() const;
    bool BeginAction(State action, const DirectX::SimpleMath::Vector3& direction, bool requiresInput = true);
    void StartActionExecution(State action, const DirectX::SimpleMath::Vector3& direction);
    void UpdatePendingAction();
    void CancelPendingAction();
    void EnterDash(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateDashVelocity(float deltaTime);
    bool CanStartAttackA() const;
    bool CanStartAttackB() const;
    bool CanStartAttackC() const;
    void EnterAttackA();
    void EnterAttackB(const DirectX::SimpleMath::Vector3& direction);
    void EnterAttackC(const DirectX::SimpleMath::Vector3& direction);
    DirectX::SimpleMath::Vector3 UpdateAttackVelocity(float speed, float deltaTime);
    DirectX::SimpleMath::Vector3 UpdateRunTurnVelocity(const DirectX::SimpleMath::Vector3& translation,
        float yaw, float deltaTime);
    void FinishAction();
    void QueueBufferedAction(State target, const DirectX::SimpleMath::Vector3& direction);
    bool TryConsumeBufferedAction();
    void UpdateCompletion(const Input& input);
    void UpdateAttackA();
    void UpdateAttackARecovery(const Input& input);
    void UpdateAttackB();
    void UpdateAttackBRecovery(const Input& input);
    void UpdateAttackC();
    void UpdateDashCompletion(const Input& input);
    void UpdateRunTurnCompletion();
    void HandleAttackAEvent(const AnimationPlaybackEvent& event);
    void HandleAttackBEvent(const AnimationPlaybackEvent& event);
    void HandleAttackCEvent(const AnimationPlaybackEvent& event);
    void HandleSwordAttackEvent(const AnimationPlaybackEvent& event, const LucianActionSettings& settings);
    void RestoreAttackHitboxWindow();
    void ExitCurrentAction();
    // 入力または自然終了から次の表示候補を求める。動作の開始条件は変更しない。
    void UpdateEarlyTransition(const Input& input);
    bool IsMovementLocked() const;
    float GetActionElapsedSeconds() const;
    float GetActionDurationSeconds() const;
    const LucianActionSettings* GetCurrentAttackSettings() const;
    bool IsAttackComboReady() const;
    void ApplyMovement(float deltaTime, const StageCollisionData& collision,
        const MovementInput& input, float attackMoveSpeed);
    void UpdateLocomotionState(float deltaTime, const MovementInput& input);

    // キャラクターと同じ寿命のメンバー。資源・物理・装備の所有権は移さない。
    LucianCharacter& m_Character;
    State m_State = State::Locomotion;
    std::optional<BufferedAction> m_BufferedAction;
    std::optional<PendingAction> m_PendingAction;
    AnimationPlaybackId m_ActionPlaybackId = 0;
    float m_CombatIdleSeconds = 0.0f;
    float m_ActionElapsedSeconds = 0.0f;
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
