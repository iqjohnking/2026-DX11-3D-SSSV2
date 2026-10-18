#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "LucianCharacter.h"

LucianActionSettings::LucianActionSettings()
    : AttackHitboxCenter(0.0f, 0.9f, -1.0f),
      AttackHitboxRadius(0.86f),
      StartSpeed(0.0f),
      MaxSpeed(0.0f),
      Acceleration(0.0f),
      Deceleration(0.0f),
      TurnDegreesPerSecond(720.0f),
      MinimumTurnSpeedScale(0.35f),
      DurationSeconds(0.0f),
      AccelerationSeconds(0.0f),
      DecelerationSeconds(0.0f),
      AllowLedgeFall(true),
      ForwardDistance(0.0f),
      MoveStartNormalizedTime(0.2f),
      MoveEndNormalizedTime(0.5f),
      TimeoutSeconds(0.0f),
      DirectionMemorySeconds(0.0f),
      DirectionDot(-0.5f),
      TurnSeconds(0.12f),
      ComboInputLeadSeconds(0.12f),
      ComboGate(1.0f),
      MoveCancelTailSeconds(0.0f),
      JumpVelocity(8.5f),
      InputBufferSeconds(0.0f)
{
}

// 動作と攻撃の調整値はここで編集する。宣言だけのヘッダーへ数値を戻さない。
LucianActionSettingsSet::LucianActionSettingsSet()
{
    CombatIdle.TimeoutSeconds = 3.0f;

    Walk.StartSpeed = 1.0f;
    Walk.MaxSpeed = 3.0f;
    Walk.Acceleration = 9.0f;
    Walk.TurnDegreesPerSecond = 1080.0f;
    Walk.MinimumTurnSpeedScale = 0.25f;

    Jog.StartSpeed = 6.0f;
    Jog.MaxSpeed = 6.0f;

    Run.StartSpeed = 9.0f;
    Run.MaxSpeed = 9.0f;
    Run.MinimumTurnSpeedScale = 0.5f;
    Run.DirectionMemorySeconds = 0.25f;

    // 仮の値。実機で調整する。
    DashForward.MaxSpeed = 12.0f;
    DashForward.DurationSeconds = 0.7f;
    DashForward.AccelerationSeconds = 0.08f;
    DashForward.DecelerationSeconds = 0.18f;
    DashForward.InputBufferSeconds = 0.15f;

    // 仮の値。実機で調整する。
    DashBackward.MaxSpeed = 12.0f;
    DashBackward.DurationSeconds = 0.7f;
    DashBackward.AccelerationSeconds = 0.08f;
    DashBackward.DecelerationSeconds = 0.18f;
    DashBackward.InputBufferSeconds = 0.15f;

    AttackA.Attack.Strength = HitStrength::Light;
    AttackA.AllowLedgeFall = false;
    AttackA.ForwardDistance = 1.2f;
    AttackA.MoveStartNormalizedTime = 0.1f;
    AttackA.MoveEndNormalizedTime = 0.3f;

    AttackARecovery.DurationSeconds = 0.5f;
    AttackARecovery.MoveCancelTailSeconds = 0.1f;

    AttackB.Attack.Strength = HitStrength::Medium;
    AttackB.Attack.KnockbackSpeed = 12.0f;
    AttackB.Attack.KnockbackSeconds = 0.20f;
    AttackB.AllowLedgeFall = false;
    AttackB.ForwardDistance = 1.0f;
    AttackB.MoveStartNormalizedTime = 0.1f;
    AttackB.MoveEndNormalizedTime = 0.3f;
    AttackB.ComboGate = 0.8f;

    AttackBRecovery.DurationSeconds = 0.8f;
    AttackBRecovery.MoveCancelTailSeconds = 0.1f;

    AttackC.Attack.Strength = HitStrength::Heavy;
    AttackC.Attack.KnockbackSpeed = 30.0f;
    AttackC.Attack.LaunchSpeed = 5.0f;
    AttackC.Attack.KnockbackSeconds = 0.45f;
    AttackC.DurationSeconds = 1.5f;
    AttackC.AllowLedgeFall = false;
    AttackC.ForwardDistance = 2.0f;
    AttackC.MoveStartNormalizedTime = 0.1f;
    AttackC.MoveEndNormalizedTime = 0.3f;

    // 仮の値。実機で調整する。
    JumpStart.InputBufferSeconds = 0.1f;

    AirIdle.MaxSpeed = 9.0f;

    Land.DurationSeconds = 0.20f;
}

namespace
{
    using State = LucianActionController::State;
    using Animation = LucianAnimationState;
    using Mode = LucianCharacter::Mode;
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

    bool HasDirection(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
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

    float AttackDistanceAt(float normalizedTime, const LucianActionSettings& settings)
    {
        const float progress = std::clamp(
            (normalizedTime - settings.MoveStartNormalizedTime) /
            (settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime),
            0.0f,
            1.0f);
        return settings.ForwardDistance * progress;
    }
}

// ===== 入力と毎フレームの処理 =====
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
        const LucianActionState target = HasDirection(input.Direction) ? State::DashForward : State::DashBackward;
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

// 動作終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング。
void LucianActionController::Update(const Input& input, const StageCollisionData& collision, float deltaTime)
{
    m_Character.m_Animation.BeginFrame();
    UpdatePendingAction();
    UpdateCompletion(input);
    LucianAnimationController& animation = m_Character.m_Animation;
    Transform& transform = m_Character.GetTransform();
    const bool wasTurning = animation.GetState() == Animation::RunTurn180;
    const DirectX::SimpleMath::Matrix worldBeforeMovement = wasTurning ? transform.GetWorldMatrix() : Matrix::Identity;
    const LucianActionSettings* attack = GetCurrentAttackSettings();
    const bool sampleBeforeMovement = m_State == State::RunTurn180 || (attack && attack->ForwardDistance > 0.0f);
    const float previousTime = animation.GetNormalizedTime();
    if (sampleBeforeMovement) animation.Update(deltaTime);
    // 区間の平均速度に変換し、再生速度と前進距離を維持する。
    const float attackSpeed = (sampleBeforeMovement && attack && deltaTime > 0.0f) ?
        (AttackDistanceAt(animation.GetNormalizedTime(), *attack) - AttackDistanceAt(previousTime, *attack)) / deltaTime : 0.0f;

    const Vector3 locomotionDirection = m_Character.GetLocomotionMoveDirection(input.Direction);
    const bool moving = HasDirection(locomotionDirection);
    const bool locked = IsMovementLocked();
    const bool dodgePending = m_PendingAction && IsDash(m_PendingAction->Target);
    const MovementInput movementInput{locomotionDirection, moving, input.Walk,
        m_Character.IsInputEnabled() && !input.Walk && (input.Run || m_IsRunning), locked,
        m_Character.IsInputEnabled() && input.JumpPressed && !locked && !dodgePending};
    ApplyMovement(deltaTime, collision, movementInput, attackSpeed);
    if (m_PendingAction && !m_Character.GetMovement().IsGrounded()) CancelPendingAction();
    if (!m_PendingAction) UpdateLocomotionState(deltaTime, movementInput);
    if (wasTurning)
    {
        const DirectX::SimpleMath::Matrix modelTransform = worldBeforeMovement * transform.GetWorldMatrix().Invert();
        if (animation.GetState() != Animation::RunTurn180) animation.RebaseBlendSource(modelTransform);
        else animation.RebaseEarlyBlendSource(modelTransform);
    }
    if (!sampleBeforeMovement) animation.Update(deltaTime);
    UpdateEarlyTransition(input);
}

// ===== 外部からの要求と取消 =====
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
    return (m_PendingAction && m_PendingAction->Target == action) ? Result::Pending : Result::Rejected;
}

void LucianActionController::RequestAttack(const Vector3& direction)
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled()) return;
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    if (!m_Character.GetMovement().IsGrounded() || (m_BufferedAction && !m_BufferedAction->RemainingSeconds)) return;
    const std::optional<LucianActionController::State> target = ResolveAttackTarget();
    if (!target) return;
    if (!IsExclusive(m_State) || IsRecovery(m_State) || IsAttackComboReady()) TryStart(*target, direction);
    else QueueBufferedAction(*target, direction);
}

void LucianActionController::Cancel()
{
    m_Character.GetMovement().StopHorizontalMovement();
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_DoubleJumpRequested = false;
    m_IsRunning = false;
    m_DashCanStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_RunDirectionMemorySeconds = 0.0f;
}

void LucianActionController::OnDeath()
{
    m_Character.GetMovement().StopHorizontalMovement();
    ExitCurrentAction();
    m_Character.m_Animation.CancelEarlyTransition();
    m_State = State::Dead;
    m_IsRunning = false;
    m_DashCanStartRun = false;
    m_DoubleJumpRequested = false;
    ClearBufferedInput();
}

// ===== 動作の開始・終了・表示切替 =====
bool LucianActionController::CanTransition(State target, const Vector3& direction, bool buffered) const
{
    if (buffered && IsDash(target))
    {
        switch (m_State)
        {
        case State::AttackA:
        case State::AttackB:
        case State::RunTurn180:
            return m_Character.m_Animation.HasFinished();
        case State::AttackARecovery:
        case State::AttackBRecovery:
            return !IsMovementLocked();
        case State::AttackC:
        case State::DashForward:
        case State::DashBackward:
            return GetActionElapsedSeconds() >= GetActionDurationSeconds();
        default:
            return false;
        }
    }

    switch (target)
    {
    case State::CombatIdle:
        return m_State == State::Locomotion || m_State == State::CombatIdle;
    case State::RunTurn180:
        return (m_State == State::Locomotion || m_State == State::CombatIdle || m_State == State::Landing) &&
            CanStartRunTurn(direction);
    case State::DashForward:
        return (m_State == State::Locomotion || m_State == State::CombatIdle || m_State == State::Landing) &&
            direction.x * direction.x + direction.z * direction.z > 1.0e-6f;
    case State::DashBackward:
        return m_State == State::Locomotion || m_State == State::CombatIdle || m_State == State::Landing;
    case State::AttackA:
        return CanStartAttackA();
    case State::AttackARecovery:
        return m_State == State::AttackA && m_Character.m_Animation.HasFinished();
    case State::AttackBRecovery:
        return m_State == State::AttackB && m_Character.m_Animation.HasFinished();
    case State::AttackB:
        return CanStartAttackB();
    case State::AttackC:
        return CanStartAttackC();
    default:
        return false;
    }
}

bool LucianActionController::BeginAction(State action, const DirectX::SimpleMath::Vector3& direction, bool requiresInput)
{
    const Animation state = GetActionAnimation(action);
    if (!m_Character.m_Animation.HasState(state)) return false;
    // 同順位の再要求では、待機中に捕まえた方向を変更しない。閃避は攻撃より優先する。
    if (m_PendingAction && GetStartPriority(action) <= GetStartPriority(m_PendingAction->Target)) return false;
    const bool started = (action != State::CombatIdle && m_Character.m_Animation.GetState() == state) ? m_Character.m_Animation.PlayStateImmediately(state) :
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
    ExitCurrentAction();
    m_ActionPlaybackId = m_Character.m_Animation.GetPlaybackId();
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
    else if (action == State::AttackA) EnterAttackA();
    else if (action == State::AttackB) EnterAttackB(horizontal);
    else if (action == State::AttackC) EnterAttackC(horizontal);
    if (IsAttack(action)) RestoreAttackHitboxWindow();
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
        const LucianActionController::BufferedAction request = *m_BufferedAction;
        ClearBufferedInput();
        const LucianActionController::Result result = TryStart(request.Target, request.Direction);
        if (result == Result::Started || result == Result::Pending) return;
    }
    switch (m_State)
    {
    case State::AttackA: UpdateAttackA(); break;
    case State::AttackARecovery: UpdateAttackARecovery(input); break;
    case State::AttackB: UpdateAttackB(); break;
    case State::AttackBRecovery: UpdateAttackBRecovery(input); break;
    case State::AttackC: UpdateAttackC(); break;
    case State::DashForward:
    case State::DashBackward: UpdateDashCompletion(input); break;
    case State::RunTurn180: UpdateRunTurnCompletion(); break;
    default: break;
    }
}

void LucianActionController::FinishAction()
{
    ExitCurrentAction();
    m_State = State::Locomotion;
    m_DashCanStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_ActionElapsedSeconds = 0.0f;
    ClearBufferedInput();
    m_AttackTurnProgress = 1.0f;
}

void LucianActionController::UpdateEarlyTransition(const Input& input)
{
    LucianAnimationController& animation = m_Character.m_Animation;
    const CharacterMovementComponent& movement = m_Character.GetMovement();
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

// ===== 先行入力と開始待ち =====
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
        const LucianActionSettings& settings = *GetCurrentAttackSettings();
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
        remainingSeconds = (target == State::DashForward) ?
            m_Character.m_ActionSettings.DashForward.InputBufferSeconds : m_Character.m_ActionSettings.DashBackward.InputBufferSeconds;
        priority = BufferPriority::Dodge;
        break;
    case State::JumpStart:
        if (m_Character.GetMovement().IsGrounded() || m_Character.GetMovement().GetVerticalVelocity() > 0.0f) return;
        remainingSeconds = m_Character.m_ActionSettings.JumpStart.InputBufferSeconds;
        priority = BufferPriority::Jump;
        break;
    default:
        return;
    }
    const Animation animation = (target == State::JumpStart) ? Animation::JumpStart : GetActionAnimation(target);
    if (!m_Character.m_Animation.HasState(animation) || (remainingSeconds && *remainingSeconds <= 0.0f)) return;
    if (m_BufferedAction && m_BufferedAction->Priority >= priority) return;
    m_BufferedAction = BufferedAction{target, direction, remainingSeconds, priority};
}

bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || !m_BufferedAction->RemainingSeconds || !IsDash(m_BufferedAction->Target) ||
        !m_Character.IsAlive() || !m_Character.IsInputEnabled() || !m_Character.GetMovement().IsGrounded()) return false;
    const LucianActionController::BufferedAction request = *m_BufferedAction;
    if (!CanTransition(request.Target, request.Direction, true)) return false;
    if (BeginAction(request.Target, request.Direction)) return true;
    return m_PendingAction && m_PendingAction->Target == request.Target;
}

void LucianActionController::UpdatePendingAction()
{
    if (!m_PendingAction) return;
    const LucianActionController::PendingAction request = *m_PendingAction;
    LucianAnimationController& animation = m_Character.m_Animation;
    if (m_State != request.Source || !m_Character.IsAlive() || !m_Character.GetMovement().IsGrounded() ||
        (request.RequiresInput && !m_Character.IsInputEnabled()) || animation.GetPendingState() != GetActionAnimation(request.Target))
    {
        CancelPendingAction();
        return;
    }
    // 表示が切り替わる瞬間にだけ、方向・時間・正式動作を初期化する。
    if (animation.TryStartPendingTransition()) StartActionExecution(request.Target, request.Direction);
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

// ===== 状態と時間の問い合わせ =====
LucianActionController::StartPriority LucianActionController::GetStartPriority(State state)
{
    if (IsDash(state)) return StartPriority::Dodge;
    if (state == State::RunTurn180) return StartPriority::Turn;
    return IsAttack(state) ? StartPriority::Attack : StartPriority::Completion;
}

const LucianActionSettings* LucianActionController::GetCurrentAttackSettings() const
{
    switch (m_State)
    {
    case State::AttackA: return &m_Character.m_ActionSettings.AttackA;
    case State::AttackB: return &m_Character.m_ActionSettings.AttackB;
    case State::AttackC: return &m_Character.m_ActionSettings.AttackC;
    default: return nullptr;
    }
}

bool LucianActionController::IsAttackComboReady() const
{
    const LucianActionSettings* settings = GetCurrentAttackSettings();
    return settings && ((settings->ComboGate >= 1.0f) ? m_Character.m_Animation.HasFinished() :
        m_Character.m_Animation.GetNormalizedTime() >= settings->ComboGate);
}

bool LucianActionController::IsMovementLocked() const
{
    if (IsRecovery(m_State))
        return GetActionElapsedSeconds() < std::max(
            0.0f,
            GetActionDurationSeconds() -
            m_Character.m_ActionSettings.Find(m_State)->MoveCancelTailSeconds);
    return IsExclusive(m_State);
}

float LucianActionController::GetActionElapsedSeconds() const
{
    // 閃避は実時間、攻撃と収刀は再生速度を反映したアニメーション時間で判定する。
    if (IsDash(m_State)) return m_ActionElapsedSeconds;
    return m_Character.m_Animation.GetNormalizedTime() * m_Character.m_Animation.GetDurationSeconds(GetActionAnimation(m_State));
}

float LucianActionController::GetActionDurationSeconds() const
{
    const Animation animation = GetActionAnimation(m_State);
    const float duration = m_Character.m_ActionSettings.Find(m_State)->DurationSeconds;
    return IsDash(m_State) ? duration : std::min(m_Character.m_Animation.GetDurationSeconds(animation), duration);
}
