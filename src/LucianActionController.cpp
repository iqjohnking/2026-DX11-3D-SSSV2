#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "LucianCharacter.h"

namespace
{
    using State = LucianActionController::State;
    using Animation = LucianAnimationState;
    using Mode = LucianCharacter::Mode;
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

    bool HasDirection(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
    bool IsDash(State state) { return state == State::DashForward || state == State::DashBackward; }
    bool IsRecovery(State state) { return state == State::AttackARecovery || state == State::AttackBRecovery; }
    bool IsAttack(State state) { return state == State::AttackA || state == State::AttackB || state == State::AttackC; }
    bool IsExclusive(State state) { return IsDash(state) || IsRecovery(state) || IsAttack(state) || state == State::RunTurn180; }

    enum class StartPriority { Completion, Attack, Turn, Dodge };
    StartPriority GetStartPriority(State state)
    {
        if (IsDash(state)) return StartPriority::Dodge;
        if (state == State::RunTurn180) return StartPriority::Turn;
        return IsAttack(state) ? StartPriority::Attack : StartPriority::Completion;
    }

    Animation GetActionAnimation(State state)
    {
        switch (state)
        {
        case State::CombatIdle: return Animation::CombatIdle;
        case State::RunTurn180: return Animation::RunTurn180;
        case State::DashForward: return Animation::DashForward;
        case State::DashBackward: return Animation::DashBackward;
        case State::AttackA: return Animation::AttackA;
        case State::AttackARecovery: return Animation::AttackARecovery;
        case State::AttackB: return Animation::AttackB;
        case State::AttackBRecovery: return Animation::AttackBRecovery;
        case State::AttackC: return Animation::AttackC;
        default: return Animation::Count;
        }
    }

    // V1 の加速・減速曲線。区間の中点で速度を評価し、移動距離へ変換する。
    float DashSpeedAt(float seconds, const LucianActionSettings& settings)
    {
        const float time = std::clamp(seconds, 0.0f, settings.DurationSeconds);
        float t = 1.0f;
        if (settings.AccelerationSeconds > 0.0f && time < settings.AccelerationSeconds)
            t = time / settings.AccelerationSeconds;
        else if (settings.DecelerationSeconds > 0.0f && time > settings.DurationSeconds - settings.DecelerationSeconds)
            t = (settings.DurationSeconds - time) / settings.DecelerationSeconds;
        return settings.MaxSpeed * t * t * (3.0f - 2.0f * t);
    }

    float AttackDistanceAt(float normalizedTime, const LucianActionSettings& settings)
    {
        const float progress = std::clamp((normalizedTime - settings.MoveStartNormalizedTime) /
            (settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime), 0.0f, 1.0f);
        return settings.ForwardDistance * progress;
    }
}

// ===== 切り替え規則: 開始条件・取消許可・時間窓 =====
bool LucianActionController::IsGateOpen(Gate gate, const Vector3& direction) const
{
    switch (gate)
    {
    case Gate::Always: return true;
    case Gate::Direction: return direction.x * direction.x + direction.z * direction.z > 1.0e-6f;
    case Gate::RunTurn:
    {
        auto horizontal = direction;
        horizontal.y = 0.0f;
        if (m_WalkRequested || m_RunDirectionMemorySeconds <= 0.0f || !HasDirection(horizontal)) return false;
        horizontal.Normalize();
        return m_PreviousRunDirection.Dot(horizontal) <= m_Character.m_Actions.RunTurn180.DirectionDot;
    }
    case Gate::Combo: return IsAttackComboReady();
    case Gate::AnimationFinished: return m_Character.m_Animation.HasFinished();
    case Gate::DurationElapsed: return GetActionElapsedSeconds() >= GetActionDurationSeconds();
    case Gate::MovementUnlocked: return !IsMovementLocked();
    case Gate::RecoveryFinished:
        return IsGateOpen(Gate::DurationElapsed, direction) || (!IsMovementLocked() && HasDirection(direction));
    }
    return false;
}

bool LucianActionController::CanTransition(State target, const Vector3& direction, bool buffered) const
{
    // 先行閃避の取消規則。通常の開始条件とは別の窓を使う。
    static constexpr std::pair<State, Gate> kCancelRules[] =
    {
        {State::AttackA, Gate::AnimationFinished}, {State::AttackB, Gate::AnimationFinished},
        {State::RunTurn180, Gate::AnimationFinished},
        {State::AttackARecovery, Gate::MovementUnlocked}, {State::AttackBRecovery, Gate::MovementUnlocked},
        {State::AttackC, Gate::DurationElapsed},
        {State::DashForward, Gate::DurationElapsed}, {State::DashBackward, Gate::DurationElapsed},
    };
    // 各行が「現在動作 → 要求動作 → 開放条件」。接地・入力有効性は TryStart が確認する。
    static constexpr TransitionRule kEntryRules[] =
    {
        {State::Locomotion, State::CombatIdle, Gate::Always},
        {State::CombatIdle, State::CombatIdle, Gate::Always},
        {State::Locomotion, State::RunTurn180, Gate::RunTurn},
        {State::CombatIdle, State::RunTurn180, Gate::RunTurn},
        {State::Landing, State::RunTurn180, Gate::RunTurn},
        {State::Locomotion, State::DashForward, Gate::Direction},
        {State::CombatIdle, State::DashForward, Gate::Direction},
        {State::Landing, State::DashForward, Gate::Direction},
        {State::Locomotion, State::DashBackward, Gate::Always},
        {State::CombatIdle, State::DashBackward, Gate::Always},
        {State::Landing, State::DashBackward, Gate::Always},
        {State::Locomotion, State::AttackA, Gate::Always},
        {State::CombatIdle, State::AttackA, Gate::Always},
        {State::Landing, State::AttackA, Gate::Always},
        {State::AttackA, State::AttackARecovery, Gate::AnimationFinished},
        {State::AttackB, State::AttackBRecovery, Gate::AnimationFinished},
        {State::AttackA, State::AttackB, Gate::Combo},
        {State::AttackARecovery, State::AttackB, Gate::Always},
        {State::AttackB, State::AttackC, Gate::Combo},
        {State::AttackBRecovery, State::AttackC, Gate::Always},
    };
    if (buffered && IsDash(target))
    {
        for (const auto& [from, gate] : kCancelRules) if (from == m_State && IsGateOpen(gate, direction)) return true;
        return false;
    }
    for (const auto& rule : kEntryRules)
        if (rule.From == m_State && rule.To == target && IsGateOpen(rule.Condition, direction)) return true;
    return false;
}

LucianActionController::Result LucianActionController::TryStart(State action, const Vector3& direction)
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled() || !std::isfinite(direction.x) ||
        !std::isfinite(direction.y) || !std::isfinite(direction.z)) return Result::Rejected;
    if (action == State::DoubleJump)
    {
        if (m_Character.GetMovement().IsGrounded() || m_HasUsedDoubleJump || IsExclusive(m_State) ||
            !m_Character.m_Animation.HasState(Animation::JumpStart)) return Result::Rejected;
        ClearBufferedInput();
        // 同じ跳躍アニメーションの途中でも、先頭から再生し直す。
        if (!m_Character.m_Animation.PlayStateImmediately(Animation::JumpStart)) return Result::Rejected;
        m_DoubleJumpRequested = true;
        m_HasUsedDoubleJump = true;
        m_State = State::DoubleJump;
        return Result::Started;
    }
    switch (action)
    {
    case State::HeavyAttackCharge:
    case State::HeavyAttack:
    case State::PodGrab:
    case State::PodHold:
    case State::PodRelease:
    case State::SelfDestruct: return Result::NotImplemented;
    default: break;
    }
    if (!m_Character.GetMovement().IsGrounded() || !CanTransition(action, direction)) return Result::Rejected;
    if (BeginAction(action, direction)) return Result::Started;
    return m_PendingAction && m_PendingAction->Target == action ? Result::Pending : Result::Rejected;
}

std::optional<LucianActionController::State> LucianActionController::ResolveAttackTarget() const
{
    if (!IsExclusive(m_State)) return State::AttackA;
    static constexpr std::pair<State, State> kComboLinks[] =
    {
        {State::AttackA, State::AttackB}, {State::AttackARecovery, State::AttackB},
        {State::AttackB, State::AttackC}, {State::AttackBRecovery, State::AttackC},
    };
    for (const auto& [from, to] : kComboLinks) if (from == m_State) return to;
    return std::nullopt;
}

// ===== 入力: 同時要求の順序と先行入力の寿命 =====
void LucianActionController::RequestAttack(const Vector3& direction)
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled()) return;
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    if (!m_Character.GetMovement().IsGrounded() || (m_BufferedAction && !m_BufferedAction->RemainingSeconds)) return;
    const auto target = ResolveAttackTarget();
    if (!target) return;
    if (!IsExclusive(m_State) || IsRecovery(m_State) || IsAttackComboReady()) TryStart(*target, direction);
    else QueueBufferedAction(*target, direction);
}

void LucianActionController::HandleInput(const Input& input, float deltaTime)
{
    m_WalkRequested = input.Walk;
    m_HasMoveInput = HasDirection(input.Direction);
    // V1 の Run は継続移動で保持する。止まる・Walk を選ぶと、前衝刺の接続資格も失う。
    if (!m_Character.IsInputEnabled() || !m_HasMoveInput || m_WalkRequested)
    {
        m_IsRunning = false;
        m_DashCanStartRun = false;
    }
    m_RunDirectionMemorySeconds = std::max(m_RunDirectionMemorySeconds - deltaTime, 0.0f);
    if (!m_Character.IsInputEnabled()) { ClearBufferedInput(); return; }
    if (m_BufferedAction && m_BufferedAction->RemainingSeconds)
    {
        *m_BufferedAction->RemainingSeconds = std::max(*m_BufferedAction->RemainingSeconds - deltaTime, 0.0f);
        if (*m_BufferedAction->RemainingSeconds <= 0.0f) ClearBufferedInput();
    }
    // 閃避 → 接地ジャンプ → 転向 → 攻撃。同じフレームの優先順序をここだけで決める。
    if (input.DashPressed)
    {
        const auto target = HasDirection(input.Direction) ? State::DashForward : State::DashBackward;
        if (TryStart(target, input.Direction) == Result::Rejected) QueueBufferedAction(target, input.Direction);
    }
    const bool dodgePending = m_PendingAction && IsDash(m_PendingAction->Target);
    const bool jumpPending = !dodgePending && m_Character.GetMovement().IsGrounded() && input.JumpPressed && (!IsExclusive(m_State) || IsRecovery(m_State));
    if (jumpPending)
    {
        CancelPendingAction();
        if (IsRecovery(m_State)) FinishAction();
    }
    if (!jumpPending && HasDirection(input.Direction) && !input.Walk) TryStart(State::RunTurn180, input.Direction);
    if (input.AttackPressed)
    {
        if (jumpPending) m_Character.SetMode(LucianCharacter::Mode::Combat);
        else RequestAttack(input.Direction);
    }
    if (input.HeavyAttackPressed)
    {
        m_Character.SetMode(LucianCharacter::Mode::Combat);
        TryStart(State::HeavyAttackCharge, input.Direction);
    }
    if (input.HeavyAttackReleased) TryStart(State::HeavyAttack, input.Direction);
    if (!m_Character.GetMovement().IsGrounded())
    {
        if (input.JumpPressed)
        {
            if (TryStart(State::DoubleJump, input.Direction) != Result::Started) QueueBufferedAction(State::JumpStart, input.Direction);
        }
        else if (input.JumpHeld) TryStart(State::PodGrab, input.Direction);
    }
    if ((m_State == State::PodGrab || m_State == State::PodHold) && input.PodReleasePressed) TryStart(State::PodRelease, input.Direction);
}

bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || !m_BufferedAction->RemainingSeconds || !IsDash(m_BufferedAction->Target) ||
        !m_Character.IsAlive() || !m_Character.IsInputEnabled() || !m_Character.GetMovement().IsGrounded()) return false;
    const auto request = *m_BufferedAction;
    if (!CanTransition(request.Target, request.Direction, true)) return false;
    if (BeginAction(request.Target, request.Direction)) return true;
    return m_PendingAction && m_PendingAction->Target == request.Target;
}

void LucianActionController::UpdateCompletion(const Input& input)
{
    if (m_PendingAction) return;
    if (!IsExclusive(m_State)) return;
    if (!m_Character.GetMovement().IsGrounded() || m_Character.m_Animation.GetState() != GetActionAnimation(m_State))
    {
        FinishAction();
        return;
    }
    if (TryConsumeBufferedAction()) return;
    if (m_BufferedAction && !m_BufferedAction->RemainingSeconds && IsAttackComboReady())
    {
        const auto request = *m_BufferedAction;
        ClearBufferedInput();
        const auto result = TryStart(request.Target, request.Direction);
        if (result == Result::Started || result == Result::Pending) return;
    }
    static constexpr TransitionRule kCompletionRules[] =
    {
        {State::AttackA, State::AttackARecovery, Gate::AnimationFinished},
        {State::AttackB, State::AttackBRecovery, Gate::AnimationFinished},
        {State::AttackARecovery, State::Locomotion, Gate::RecoveryFinished},
        {State::AttackBRecovery, State::Locomotion, Gate::RecoveryFinished},
        {State::AttackC, State::Locomotion, Gate::DurationElapsed},
        {State::DashForward, State::Locomotion, Gate::DurationElapsed},
        {State::DashBackward, State::Locomotion, Gate::DurationElapsed},
        {State::RunTurn180, State::Locomotion, Gate::AnimationFinished},
    };
    for (const auto& rule : kCompletionRules)
    {
        if (rule.From != m_State || !IsGateOpen(rule.Condition, input.Direction)) continue;
        if (rule.To == State::Locomotion)
        {
            if (m_State == State::DashForward && m_DashCanStartRun &&
                HasDirection(input.Direction) && !input.Walk)
            {
                m_IsRunning = true;
                m_PreviousRunDirection = m_DashDirection;
                m_RunDirectionMemorySeconds = m_Character.m_Actions.Run.DirectionMemorySeconds;
            }
            FinishAction();
        }
        else BeginAction(rule.To, Vector3::Zero, false);
        return;
    }
}

void LucianActionController::OnDeath()
{
    m_Character.m_Animation.CancelEarlyTransition();
    m_State = State::Dead;
    m_IsRunning = false;
    m_DashCanStartRun = false;
    m_DoubleJumpRequested = false;
    ClearBufferedInput();
}

void LucianActionController::CancelPendingAction()
{
    m_PendingAction.reset();
    m_Character.m_Animation.CancelPendingTransition();
}

void LucianActionController::ClearBufferedInput()
{
    m_BufferedAction.reset();
    CancelPendingAction();
}

void LucianActionController::Cancel()
{
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_DoubleJumpRequested = false;
    m_IsRunning = false;
    m_DashCanStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_RunDirectionMemorySeconds = 0.0f;
}

void LucianActionController::UpdatePendingAction()
{
    if (!m_PendingAction) return;
    const auto request = *m_PendingAction;
    auto& animation = m_Character.m_Animation;
    if (m_State != request.Source || !m_Character.IsAlive() || !m_Character.GetMovement().IsGrounded() ||
        (request.RequiresInput && !m_Character.IsInputEnabled()) || animation.GetPendingState() != GetActionAnimation(request.Target))
    {
        CancelPendingAction();
        return;
    }
    // 表示が切り替わる瞬間にだけ、方向・時間・正式動作を初期化する。
    if (animation.TryStartPendingTransition()) StartActionExecution(request.Target, request.Direction);
}

void LucianActionController::QueueBufferedAction(State target, const DirectX::SimpleMath::Vector3& direction)
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled() || !std::isfinite(direction.x) ||
        !std::isfinite(direction.y) || !std::isfinite(direction.z)) return;
    std::optional<float> remainingSeconds;
    BufferPriority priority = BufferPriority::Jump;
    // 入槽条件・有効時間・優先順位をまとめる。同順位の後入力は方向も時間も更新しない。
    switch (target)
    {
    case State::AttackB:
    case State::AttackC:
    {
        if (!m_Character.GetMovement().IsGrounded() || !IsAttack(m_State) || ResolveAttackTarget() != target) return;
        const auto& settings = *GetAttackMovementSettings();
        const float remaining = (settings.ComboGate - m_Character.m_Animation.GetNormalizedTime()) *
            m_Character.m_Animation.GetDurationSeconds(GetActionAnimation(m_State));
        if (remaining <= 0.0f || remaining > settings.ComboInputLeadSeconds) return;
        priority = BufferPriority::Attack;
        // 攻撃は門檻か行動解除まで保持する。秒数では失効させない。
        break;
    }
    case State::DashForward:
    case State::DashBackward:
        if (!m_Character.GetMovement().IsGrounded() || !IsExclusive(m_State) ||
            (target == State::DashForward && direction.x * direction.x + direction.z * direction.z <= 1.0e-6f)) return;
        remainingSeconds = target == State::DashForward ?
            m_Character.m_Actions.DashForward.InputBufferSeconds : m_Character.m_Actions.DashBackward.InputBufferSeconds;
        priority = BufferPriority::Dodge;
        break;
    case State::JumpStart:
        if (m_Character.GetMovement().IsGrounded() || m_Character.GetMovement().GetVerticalVelocity() > 0.0f) return;
        remainingSeconds = m_Character.m_Actions.JumpStart.InputBufferSeconds;
        priority = BufferPriority::Jump;
        break;
    default:
        return;
    }
    const auto animation = target == State::JumpStart ? Animation::JumpStart : GetActionAnimation(target);
    if (!m_Character.m_Animation.HasState(animation) || (remainingSeconds && *remainingSeconds <= 0.0f)) return;
    if (m_BufferedAction && m_BufferedAction->Priority >= priority) return;
    m_BufferedAction = BufferedAction{target, direction, remainingSeconds, priority};
}

bool LucianActionController::BeginAction(State action, const DirectX::SimpleMath::Vector3& direction, bool requiresInput)
{
    const auto state = GetActionAnimation(action);
    if (!m_Character.m_Animation.HasState(state)) return false;
    // 同順位の再要求では、待機中に捕まえた方向を変更しない。閃避は攻撃より優先する。
    if (m_PendingAction && GetStartPriority(action) <= GetStartPriority(m_PendingAction->Target)) return false;
    const bool started = action != State::CombatIdle && m_Character.m_Animation.GetState() == state ? m_Character.m_Animation.PlayStateImmediately(state) :
        m_Character.m_Animation.TransitionTo(state);
    if (!started)
    {
        if (m_Character.m_Animation.GetPendingState() == state)
        {
            m_PendingAction = PendingAction{m_State, action, direction, requiresInput};
            m_BufferedAction.reset();
            if (IsDash(action)) m_DashCanStartRun = action == State::DashForward && !m_WalkRequested;
        }
        return false;
    }
    if (IsDash(action)) m_DashCanStartRun = action == State::DashForward && !m_WalkRequested;
    StartActionExecution(action, direction);
    return true;
}

void LucianActionController::StartActionExecution(State action, const Vector3& direction)
{
    m_PendingAction.reset();
    m_State = action;
    m_PreviousMoveDirection = Vector3::Zero;
    if (action != State::DashForward) m_DashCanStartRun = false;
    if (IsAttack(action)) m_IsRunning = false;
    else if (action == State::RunTurn180) m_IsRunning = m_HasMoveInput && !m_WalkRequested;
    if (action == State::CombatIdle) { m_Character.SetMode(Mode::Combat); return; }
    m_ActionElapsedSeconds = 0.0f;
    m_BufferedAction.reset();
    m_RunDirectionMemorySeconds = 0.0f;
    m_AttackTurnProgress = 1.0f;
    m_ActionStartYaw = m_Character.GetTransform().GetRotation().y;
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (horizontal.LengthSquared() > 1.0e-6f) horizontal.Normalize();
    if (IsDash(action)) EnterDash(horizontal);
    else if (IsAttack(action)) EnterAttack(horizontal);
}

// ===== 閃避: 開始方向と時間曲線 =====
void LucianActionController::EnterDash(const Vector3& horizontal)
{
    if (m_State == State::DashForward)
    {
        m_DashDirection = horizontal;
        auto rotation = m_Character.GetTransform().GetRotation();
        rotation.y = std::atan2(-horizontal.x, -horizontal.z);
        m_Character.GetTransform().SetRotation(rotation);
    }
    else
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
}

Vector3 LucianActionController::UpdateDash(float deltaTime)
{
    const auto& settings = *m_Character.m_Actions.Find(GetActionAnimation(m_State));
    const float start = std::clamp(m_ActionElapsedSeconds, 0.0f, settings.DurationSeconds);
    const float end = std::clamp(m_ActionElapsedSeconds + deltaTime, 0.0f, settings.DurationSeconds);
    const auto displacement = m_DashDirection * DashSpeedAt((start + end) * 0.5f, settings) * (end - start);
    m_ActionElapsedSeconds += deltaTime;
    return displacement;
}

// ===== 攻撃 A/B/C: 入力方向の固定・前進・接続時の転向 =====
void LucianActionController::EnterAttack(const Vector3& horizontal)
{
    m_AttackMoveDirection = m_State != State::AttackA && HasDirection(horizontal) ?
        horizontal : Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(Mode::Combat);
    m_Character.m_Sword.Attack();
    if (m_State != State::AttackA && HasDirection(horizontal))
    {
        m_AttackTurnStartYaw = m_Character.GetTransform().GetRotation().y;
        m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
            std::atan2(-horizontal.x, -horizontal.z) - m_AttackTurnStartYaw, DirectX::XM_2PI);
        m_AttackTurnProgress = 0.0f;
    }
}

Vector3 LucianActionController::UpdateAttack(float distance, float deltaTime)
{
    if ((m_State == State::AttackB || m_State == State::AttackC) && m_AttackTurnProgress < 1.0f)
    {
        const float seconds = GetAttackMovementSettings()->TurnSeconds;
        m_AttackTurnProgress = seconds > 0.0f ? std::min(m_AttackTurnProgress + deltaTime / seconds, 1.0f) : 1.0f;
        auto rotation = m_Character.GetTransform().GetRotation();
        rotation.y = m_AttackTurnStartYaw + (m_AttackTurnTargetYaw - m_AttackTurnStartYaw) * m_AttackTurnProgress;
        m_Character.GetTransform().SetRotation(rotation);
    }
    return m_AttackMoveDirection * distance;
}

// ===== 走行転向: 開始時の座標系で Root Motion を一度だけ適用する =====
Vector3 LucianActionController::UpdateRunTurn(const Vector3& translation, float yaw)
{
    auto& transform = m_Character.GetTransform();
    auto rotation = transform.GetRotation();
    rotation.y += yaw;
    transform.SetRotation(rotation);
    return Vector3::TransformNormal(translation,
        Matrix::CreateScale(transform.GetScale()) * Matrix::CreateRotationY(m_ActionStartYaw));
}

void LucianActionController::FinishAction()
{
    m_State = State::Locomotion;
    m_DashCanStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_ActionElapsedSeconds = 0.0f;
    ClearBufferedInput();
    m_AttackTurnProgress = 1.0f;
}

const LucianActionSettings* LucianActionController::GetAttackMovementSettings() const
{
    switch (m_State)
    {
    case State::AttackA: return &m_Character.m_Actions.AttackA;
    case State::AttackB: return &m_Character.m_Actions.AttackB;
    case State::AttackC: return &m_Character.m_Actions.AttackC;
    default: return nullptr;
    }
}

bool LucianActionController::IsAttackComboReady() const
{
    const auto* settings = GetAttackMovementSettings();
    return settings && (settings->ComboGate >= 1.0f ? m_Character.m_Animation.HasFinished() :
        m_Character.m_Animation.GetNormalizedTime() >= settings->ComboGate);
}

float LucianActionController::GetActionElapsedSeconds() const
{
    // 閃避は実時間、攻撃と収刀は再生速度を反映したアニメーション時間で判定する。
    if (IsDash(m_State)) return m_ActionElapsedSeconds;
    return m_Character.m_Animation.GetNormalizedTime() * m_Character.m_Animation.GetDurationSeconds(GetActionAnimation(m_State));
}

float LucianActionController::GetActionDurationSeconds() const
{
    const auto animation = GetActionAnimation(m_State);
    const float duration = m_Character.m_Actions.Find(animation)->DurationSeconds;
    return IsDash(m_State) ? duration : std::min(m_Character.m_Animation.GetDurationSeconds(animation), duration);
}

bool LucianActionController::IsMovementLocked() const
{
    if (IsRecovery(m_State))
        return GetActionElapsedSeconds() < std::max(0.0f, GetActionDurationSeconds() -
            m_Character.m_Actions.Find(GetActionAnimation(m_State))->MoveCancelTailSeconds);
    return IsExclusive(m_State);
}

void LucianActionController::ApplyMovement(float deltaTime, const StageCollisionData& stageCollision,
    const MovementInput& locomotionInput, float attackMoveDistance)
{
    using namespace DirectX::SimpleMath;
    auto& movement = m_Character.GetMovement();
    const auto& groundSpeed = locomotionInput.Walk ? m_Character.m_Actions.Walk :
        locomotionInput.Run ? m_Character.m_Actions.Run : m_Character.m_Actions.Jog;
    // 通常移動は V1 の固定速度と曲線旋回。空中には既存の速度上限を適用する。
    const bool useAirSpeed = !movement.IsGrounded() || locomotionInput.JumpRequested;
    const float speed = useAirSpeed ? std::min(groundSpeed.MaxSpeed, m_Character.m_Actions.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const auto rootMotion = m_Character.m_Animation.ConsumeRootMotionDelta();
    // 壁に阻まれた分は持ち越さず、今回のアニメーション区間の距離だけを渡す。
    Vector3 displacement = m_AttackMoveDirection * attackMoveDistance;
    if (m_State == State::RunTurn180) displacement = UpdateRunTurn(rootMotion.Translation, rootMotion.Yaw);
    else if (IsDash(m_State)) displacement = UpdateDash(deltaTime);
    else if (IsAttack(m_State)) displacement = UpdateAttack(attackMoveDistance, deltaTime);
    else if (!locomotionInput.MovementLocked && locomotionInput.Moving)
    {
        Vector3 direction = locomotionInput.Direction;
        direction.y = 0.0f;
        direction.Normalize();
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        const float targetYaw = std::atan2(-direction.x, -direction.z);
        const float maxTurn = DirectX::XMConvertToRadians(groundSpeed.TurnDegreesPerSecond) * deltaTime;
        float movementYaw = targetYaw;
        float speedScale = 1.0f;
        if (movement.IsGrounded() && HasDirection(m_PreviousMoveDirection))
        {
            const float previousYaw = std::atan2(-m_PreviousMoveDirection.x, -m_PreviousMoveDirection.z);
            float turnDelta = std::remainder(targetYaw - previousYaw, DirectX::XM_2PI);
            if (std::abs(std::abs(turnDelta) - DirectX::XM_PI) < 0.001f)
                turnDelta = DirectX::XM_PI * m_LastTurnSign;
            else if (std::abs(turnDelta) > 0.001f)
                m_LastTurnSign = turnDelta > 0.0f ? 1.0f : -1.0f;
            movementYaw = previousYaw + std::clamp(turnDelta, -maxTurn, maxTurn);
            direction = Vector3(-std::sin(movementYaw), 0.0f, -std::cos(movementYaw));
            const float turnAmount = std::min(std::abs(turnDelta) / DirectX::XM_PIDIV2, 1.0f);
            speedScale = 1.0f - (1.0f - groundSpeed.MinimumTurnSpeedScale) * turnAmount;
        }
        float facingDelta = std::remainder(movementYaw - rotation.y, DirectX::XM_2PI);
        if (std::abs(std::abs(facingDelta) - DirectX::XM_PI) < 0.001f)
            facingDelta = DirectX::XM_PI * m_LastTurnSign;
        rotation.y += std::clamp(facingDelta, -maxTurn * 2.0f, maxTurn * 2.0f);
        m_Character.GetTransform().SetRotation(rotation);
        displacement = direction * speed * speedScale * deltaTime;
        m_PreviousMoveDirection = direction;
    }
    else m_PreviousMoveDirection = Vector3::Zero;
    movement.Update(m_Character.GetTransform(), stageCollision, displacement,
        locomotionInput.JumpRequested, deltaTime,
        m_DoubleJumpRequested ? std::optional<float>(m_Character.m_Actions.DoubleJump.JumpVelocity) : std::nullopt);
    m_DoubleJumpRequested = false;
    if (movement.IsGrounded()) m_HasUsedDoubleJump = false;
    if (movement.DidJumpThisFrame())
        m_BufferedAction.reset();
    else if (m_BufferedAction && m_BufferedAction->Target == State::JumpStart &&
        movement.IsGrounded() && !locomotionInput.MovementLocked)
    {
        // 着地したフレームで初速だけ適用する。deltaTime を二度進めない。
        movement.Update(m_Character.GetTransform(), stageCollision, Vector3::Zero, true, 0.0f);
        if (movement.DidJumpThisFrame()) m_BufferedAction.reset();
    }

}

void LucianActionController::UpdateLocomotionState(float deltaTime, const MovementInput& locomotionInput)
{
    auto& movement = m_Character.GetMovement();

    if (IsExclusive(m_State))
    {
        m_CombatIdleSeconds = 0.0f;
        if (movement.IsGrounded()) return;
        FinishAction();
    }
    const Animation current = m_Character.m_Animation.GetState();
    const Animation idle = m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle;
    Animation next = !locomotionInput.Moving ? idle : locomotionInput.Walk ? Animation::Walk :
        locomotionInput.Run ? Animation::Run : Animation::Jog;
    if (movement.DidJumpThisFrame()) next = Animation::JumpStart;
    else if (!movement.IsGrounded())
        next = current == Animation::JumpStart && !m_Character.m_Animation.HasFinished() ? Animation::JumpStart : Animation::AirIdle;
    else if (movement.DidLandThisFrame()) next = Animation::Land;
    else if (!locomotionInput.Moving && current == Animation::Land && !m_Character.m_Animation.HasFinished()) next = Animation::Land;
    // 戦闘待機を連続して再生した時間だけを数え、走行・空中・着地中は収刀しない。
    if (next == Animation::CombatIdle)
    {
        m_CombatIdleSeconds = current == Animation::CombatIdle ? m_CombatIdleSeconds + deltaTime : 0.0f;
        if (m_CombatIdleSeconds >= m_Character.m_Actions.CombatIdle.TimeoutSeconds)
        {
            m_Character.SetMode(Mode::Normal);
            next = Animation::Idle;
        }
    }
    else
        m_CombatIdleSeconds = 0.0f;
    const bool animationStarted = m_Character.m_Animation.TransitionTo(next);
    if (next == Animation::Run && locomotionInput.Moving && movement.IsGrounded())
    {
        m_PreviousRunDirection = m_PreviousMoveDirection;
        m_PreviousRunDirection.Normalize();
        m_RunDirectionMemorySeconds = m_Character.m_Actions.Run.DirectionMemorySeconds;
    }
    else if (!movement.IsGrounded()) m_RunDirectionMemorySeconds = 0.0f;
    // 待機と移動・ジャンプを記録する。CombatIdle は移動を妨げない。
    const bool playingDoubleJump = m_State == State::DoubleJump && next == Animation::JumpStart;
    if (animationStarted && !playingDoubleJump)
        m_State = next == Animation::JumpStart ? State::JumpStart : next == Animation::AirIdle ?
            State::Airborne : next == Animation::Land ? State::Landing : next == Animation::CombatIdle ?
            State::CombatIdle : State::Locomotion;
}

void LucianActionController::UpdateEarlyTransition(const Input& input)
{
    auto& animation = m_Character.m_Animation;
    const auto& movement = m_Character.GetMovement();
    const bool moving = HasDirection(input.Direction);
    const bool run = !input.Walk && (input.Run || m_IsRunning ||
        (m_State == State::DashForward && m_DashCanStartRun));
    const Animation ground = !moving ? (m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle) :
        input.Walk ? Animation::Walk : run ? Animation::Run : Animation::Jog;
    std::optional<Animation> next;
    if (m_PendingAction)
        next = GetActionAnimation(m_PendingAction->Target);
    else if (IsExclusive(m_State) && movement.IsGrounded())
    {
        // 有効な先行入力を自然終了より優先する。入力のない攻撃連段は予測しない。
        if (m_BufferedAction && m_BufferedAction->Target != State::JumpStart)
            next = GetActionAnimation(m_BufferedAction->Target);
        else if (m_State == State::AttackA) next = Animation::AttackARecovery;
        else if (m_State == State::AttackB) next = Animation::AttackBRecovery;
        else next = ground;
    }
    else if (!movement.IsGrounded() && animation.GetState() == Animation::JumpStart)
        next = Animation::AirIdle;
    else if (movement.IsGrounded() && animation.GetState() == Animation::Land)
        next = ground;
    else if (animation.GetState() == Animation::CombatIdle && !moving && movement.IsGrounded())
        next = Animation::Idle;
    animation.PrepareEarlyTransition(next);
}

// 動作終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング。
void LucianActionController::Update(const Input& input, const StageCollisionData& collision, float deltaTime)
{
    UpdatePendingAction();
    UpdateCompletion(input);
    auto& animation = m_Character.m_Animation;
    auto& transform = m_Character.GetTransform();
    const bool wasTurning = animation.GetState() == Animation::RunTurn180;
    const auto worldBeforeMovement = wasTurning ? transform.GetWorldMatrix() : Matrix::Identity;
    const auto* attack = GetAttackMovementSettings();
    const bool sampleBeforeMovement = m_State == State::RunTurn180 || (attack && attack->ForwardDistance > 0.0f);
    const float previousTime = animation.GetNormalizedTime();
    if (sampleBeforeMovement) animation.Update(deltaTime);
    const float attackDistance = sampleBeforeMovement && attack ?
        AttackDistanceAt(animation.GetNormalizedTime(), *attack) - AttackDistanceAt(previousTime, *attack) : 0.0f;

    const bool moving = HasDirection(input.Direction);
    const bool locked = IsMovementLocked();
    const bool dodgePending = m_PendingAction && IsDash(m_PendingAction->Target);
    const MovementInput movementInput{input.Direction, moving, input.Walk,
        m_Character.IsInputEnabled() && !input.Walk && (input.Run || m_IsRunning), locked,
        m_Character.IsInputEnabled() && input.JumpPressed && !locked && !dodgePending};
    ApplyMovement(deltaTime, collision, movementInput, attackDistance);
    if (m_PendingAction && !m_Character.GetMovement().IsGrounded()) CancelPendingAction();
    if (!m_PendingAction) UpdateLocomotionState(deltaTime, movementInput);
    if (wasTurning)
    {
        const auto modelTransform = worldBeforeMovement * transform.GetWorldMatrix().Invert();
        if (animation.GetState() != Animation::RunTurn180) animation.RebaseBlendSource(modelTransform);
        else animation.RebaseEarlyBlendSource(modelTransform);
    }
    if (!sampleBeforeMovement) animation.Update(deltaTime);
    UpdateEarlyTransition(input);
}
