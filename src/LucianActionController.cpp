#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "LucianCharacter.h"

// 処理の流れ：
//   HandleInput … 当フレームの入力を、開始・開始待ち・先行入力のどれかに振り分ける。
//   Update      … 開始待ちの確定 → 動作の終了判定 → 移動 → 通常状態 → 次の表示の予約。
// 動作ごとの細かい処理（攻撃・閃避・旋回・移動）は LucianAction_*.cpp に置く。

namespace
{
    using State = LucianActionController::State;
    using Animation = LucianAnimationState;
    using Mode = LucianCharacter::Mode;
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

    bool HasDirection(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }

    // 攻撃の前進窓の中で、指定した再生位置までに進む距離。
    float AttackDistanceAt(float normalizedTime, const LucianActionPhaseSettings& settings)
    {
        const float progress = std::clamp(
            (normalizedTime - settings.MoveStartNormalizedTime) /
            (settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime),
            0.0f,
            1.0f);
        return settings.ForwardDistance * progress;
    }
}

// ===== 毎フレームの処理 =====

// 入力を動作要求へ変換する。同一フレームは閃避 → ジャンプ → 重攻撃 → 通常攻撃の順。
// 閃避が受け付けられたフレームでは、他の動作入力を処理しない。
void LucianActionController::HandleInput(const Input& input, float deltaTime)
{
    deltaTime = (std::isfinite(deltaTime) && deltaTime > 0.0f) ? deltaTime : 0.0f;
    m_WalkRequested = input.Walk;
    m_HasMoveInput = HasDirection(input.Direction);
    m_GroundJumpRequested = false;
    if (!m_Character.IsInputEnabled() || !m_HasMoveInput || m_WalkRequested)
    {
        m_IsRunning = false;
        m_DashCanStartRun = false;
    }
    m_RunDirectionMemorySeconds = std::max(m_RunDirectionMemorySeconds - deltaTime, 0.0f);
    if (!CanHandleActionInput(input.Direction)) { ClearBufferedInput(); return; }
    if (m_BufferedAction)
    {
        m_BufferedAction->RemainingSeconds -= deltaTime;
        if (m_BufferedAction->RemainingSeconds < 0.0f) m_BufferedAction.reset();
    }
    if (input.AttackPressed || input.HeavyAttackPressed) m_Character.SetMode(Mode::Combat);
    // 同じフレームだけ閃避 > ジャンプ > 重攻撃 > 通常攻撃。次のフレームは新しい選択を優先する。
    if (input.DashPressed && RequestInputAction(HasDirection(input.Direction) ? State::DashForward : State::DashBackward, input.Direction)) return;
    if (input.JumpPressed)
    {
        if (!m_Character.GetMovement().IsGrounded() && RequestInputAction(State::DoubleJump, input.Direction)) return;
        if (RequestInputAction(State::JumpStart, input.Direction)) return;
    }
    if (input.HeavyAttackPressed && RequestInputAction(m_Character.GetMovement().IsGrounded() ? State::HeavyAttack : State::AirHeavyAttack, input.Direction)) return;
    if (input.AttackPressed)
    {
        const std::optional<State> target = GetAttackInputTarget(input.Direction);
        if (target && RequestInputAction(*target, input.Direction)) return;
    }
    if (!m_PendingAction && !m_BufferedAction && HasDirection(input.Direction) && !input.Walk) TryStart(State::RunTurn180, input.Direction);
}

// 開始待ちの確定 → 動作の終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング
// → 時間を進めた後の終了判定と、終了した動作から通常状態への切替 → 先行表示の予約。
void LucianActionController::Update(const Input& input, const StageCollisionData& collision, float deltaTime)
{
    deltaTime = (std::isfinite(deltaTime) && deltaTime > 0.0f) ? deltaTime : 0.0f;
    LucianAnimationController& animation = m_Character.m_Animation;
    UpdatePendingAction();
    UpdateCompletion(input);
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
    if (phase) m_PhaseElapsedSeconds += deltaTime * phase->Playback.PlaybackSpeed;
    Transform& transform = m_Character.GetTransform();
    const bool wasTurning = m_State == State::RunTurn180;
    const Matrix worldBeforeMovement = wasTurning ? transform.GetWorldMatrix() : Matrix::Identity;
    const bool sampleBeforeMovement = IsExclusive(m_State);
    const float previousTime = animation.GetNormalizedTime();
    if (sampleBeforeMovement) animation.Update(deltaTime);
    const float attackSpeed = (sampleBeforeMovement && phase && IsInAttackSwing() && m_State != State::AirHeavyAttack && deltaTime > 0.0f) ?
        (AttackDistanceAt(animation.GetNormalizedTime(), *phase) - AttackDistanceAt(previousTime, *phase)) / deltaTime : 0.0f;
    // 動作時計で通過したイベントを処理してから移動する。接地・中断ではこの後に判定を閉じる。
    DispatchActionEvents(m_PreviousPhaseSeconds);
    const MovementInput movementInput = MakeMovementInput(input);
    ApplyMovement(deltaTime, collision, movementInput, attackSpeed);
    m_GroundJumpRequested = false;
    if (m_PendingAction && !m_Character.GetMovement().IsGrounded()) CancelPendingAction();
    const bool phaseStartedAfterMovement = !m_PendingAction && UpdateLocomotionState(deltaTime, movementInput);
    if (wasTurning)
    {
        const Matrix correction = worldBeforeMovement * transform.GetWorldMatrix().Invert();
        if (animation.GetState() != Animation::RunTurn180) animation.RebaseBlendSource(correction);
        else animation.RebaseEarlyBlendSource(correction);
    }
    if (!sampleBeforeMovement)
    {
        animation.Update(deltaTime);
        // 移動後に始まった跳躍・着地は、その動作の時計を今回の更新分だけ進める。
        if (phaseStartedAfterMovement)
        {
            const LucianActionPhaseSettings* currentPhase = GetCurrentPhaseSettings();
            if (currentPhase)
            {
                const float previousSeconds = m_PhaseElapsedSeconds;
                m_PhaseElapsedSeconds += deltaTime * currentPhase->Playback.PlaybackSpeed;
                DispatchActionEvents(previousSeconds);
            }
        }
    }
    // 時間を進めたフレームで窓を確認する。最後の入力を自然終了より先に消費する。
    const bool wasExclusive = IsExclusive(m_State);
    UpdateCompletion(input);
    if (m_GroundJumpRequested)
    {
        m_Character.GetMovement().Update(transform, collision, m_Character.GetMovement().GetVelocity(), true, 0.0f);
        m_GroundJumpRequested = false;
        UpdateLocomotionState(0.0f, movementInput);
    }
    else if (wasExclusive && !IsExclusive(m_State) && !m_PendingAction)
    {
        // 自然終了した動作の次の表示を、同じ更新で正式に始める。翌フレームまで待つと先行表示が取り消される。
        // 時間と移動は進めない。Run 接続など終了処理で変わった意図は読み直す。
        // 先行表示と同じ目標なら、表示中の混合は BeginTransition がそのまま引き継ぐ。
        UpdateLocomotionState(0.0f, MakeMovementInput(input));
    }
    UpdateEarlyTransition(input);
}

// 通常移動の意図。終了処理の後も同じ規則で作り直せるように一か所で組み立てる。
LucianActionController::MovementInput LucianActionController::MakeMovementInput(const Input& input) const
{
    const Vector3 direction = m_Character.GetLocomotionMoveDirection(input.Direction);
    return MovementInput{direction, HasDirection(direction), input.Walk,
        m_Character.IsInputEnabled() && !input.Walk && (input.Run || m_IsRunning), IsMovementLocked(), m_GroundJumpRequested};
}

// ===== 外部からの要求 =====

// 動作の開始を要求する。今すぐ始まれば Started、表示の切替待ちなら Pending を返す。
LucianActionController::Result LucianActionController::TryStart(State action, const Vector3& direction)
{
    if (!CanHandleActionInput(direction)) return Result::Rejected;
    // 予約済みで未実装の動作。入口だけを明示し、状態は変更しない。
    switch (action)
    {
    case State::HeavyAttackCharge:
    case State::PodGrab:
    case State::PodHold:
    case State::PodRelease:
    case State::SelfDestruct: return Result::NotImplemented;
    default: break;
    }
    if (!CanStartAction(action, direction))
    {
        // 同じ動作が開始待ちなら待機中として返し、呼び出し側が先行入力を重ねないようにする。
        const bool waiting = m_PendingAction && m_PendingAction->Target == action &&
            m_Character.GetMovement().IsGrounded() && CanTransition(action, direction);
        return waiting ? Result::Pending : Result::Rejected;
    }
    if (action == State::JumpStart)
    {
        CancelPendingAction();
        if (IsExclusive(m_State)) FinishAction();
        m_BufferedAction.reset();
        m_GroundJumpRequested = true;
        return Result::Started;
    }
    if (action == State::DoubleJump)
    {
        ClearBufferedInput();
        const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main);
        if (!phase) return Result::Rejected;
        LucianAnimationController& animation = m_Character.m_Animation;
        m_Character.m_Playbacks[static_cast<std::size_t>(Animation::JumpStart)] = phase->Playback;
        AnimationTransitionSettings transition = animation.GetTransitionSettings(animation.GetState(), Animation::JumpStart);
        // 物理側は同じ更新で跳ぶため、表示の Exit Time で待たない。混合方法は遷移設定に従う。
        transition.StartMode = AnimationTransitionStartMode::Immediate;
        // 同じ跳躍アニメーションの途中でも、先頭から混合し直す。上昇速度は移動側が次の更新で与える。
        if (!animation.RestartTransition(Animation::JumpStart, transition)) return Result::Rejected;
        m_DoubleJumpRequested = true;
        m_HasUsedDoubleJump = true;
        m_State = State::DoubleJump;
        m_Phase = ActionPhase::Main;
        m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
        BeginActionEvents(true);
        return Result::Started;
    }
    if (BeginAction(action, direction)) return Result::Started;
    return (m_PendingAction && m_PendingAction->Target == action) ? Result::Pending : Result::Rejected;
}

// 軽攻撃の入力。連段の受付時刻前なら先行入力として保存する。
void LucianActionController::RequestAttack(const Vector3& direction)
{
    if (!CanHandleActionInput(direction)) return;
    m_Character.SetMode(Mode::Combat);
    const std::optional<State> target = GetAttackInputTarget(direction);
    if (target) RequestInputAction(*target, direction);
}

// アニメーションプレビューの開始・終了時に、動作と移動の意図をすべて捨てる。
void LucianActionController::Cancel()
{
    m_Character.GetMovement().StopHorizontalMovement();
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_DoubleJumpRequested = false;
    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
}

// 被弾動作を伴う攻撃（ノックバック）による強制中断。動作・先行入力・開始待ちをすべて捨てる。
// ノックバック中は CanHandleActionInput が入力を拒否するため、終わるまで新しい動作は始まらない。
void LucianActionController::OnKnockback()
{
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_DoubleJumpRequested = false;
    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
}

// 死亡後は Dead に固定し、以後の要求をすべて拒否する。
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

// ===== 開始条件の判定 =====
// 実際の要求と操作提示の両方から呼ぶ。状態を変更しない。

// 生存・入力有効・ノックバック中でない・プレビュー外で、方向が有限値のときだけ操作を受け付ける。
bool LucianActionController::CanHandleActionInput(const Vector3& direction) const
{
    return m_Character.IsActive() && m_Character.IsAlive() && m_Character.IsInputEnabled() &&
        !m_Character.GetMovement().IsKnockbackActive() &&
        !m_Character.m_Animation.IsPreviewing() && std::isfinite(direction.x) &&
        std::isfinite(direction.y) && std::isfinite(direction.z);
}

// 接地条件と取消窓を分ける。閃避・先行入力・操作提示も同じ窓を読む。
bool LucianActionController::CanStartGroundJump() const
{
    if (!CanHandleActionInput(Vector3::Zero) || !m_Character.GetMovement().IsGrounded()) return false;
    const std::optional<float> delay = GetCancelDelaySeconds(State::JumpStart);
    return delay && *delay <= 1.0e-6f;
}

// 各動作の開始条件。空中動作と重攻撃は専用の条件、それ以外は地上での遷移規則に従う。
bool LucianActionController::CanStartAction(State action, const Vector3& direction) const
{
    if (!CanHandleActionInput(direction)) return false;
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (action == State::JumpStart) return CanStartGroundJump();
    if (action == State::DoubleJump)
    {
        // ノックバック中は CanHandleActionInput が拒否するため、空中ジャンプの回数も消費しない。
        return !movement.IsGrounded() && !m_HasUsedDoubleJump &&
            !IsExclusive(m_State) && m_Character.m_Animation.HasState(Animation::JumpStart);
    }
    if (action == State::HeavyAttack)
        return CanStartHeavyAttack() && CanBeginAction(action);
    if (action == State::AirHeavyAttack)
        return CanStartAirHeavyAttack() && m_Character.m_Animation.HasState(Animation::AirHeavyAttack);
    return movement.IsGrounded() && CanTransition(action, direction) && CanBeginAction(action);
}

// 現在の状態から目標へ移れるか。新規入力と先行入力で同じ条件を使う。
bool LucianActionController::CanTransition(State target, const Vector3& direction) const
{
    switch (target)
    {
    case State::CombatIdle: return !IsExclusive(m_State);
    case State::RunTurn180: return !IsExclusive(m_State) && CanStartRunTurn(direction);
    case State::DashForward:
    case State::DashBackward:
    {
        if (target == State::DashForward && !HasDirection(direction)) return false;
        const std::optional<float> delay = GetCancelDelaySeconds(target);
        return delay && *delay <= 1.0e-6f;
    }
    case State::AttackA: return CanStartAttackA();
    case State::AttackB: return CanStartAttackB();
    case State::AttackC: return CanStartAttackC();
    default: return false;
    }
}

// 開始待ちへの上書きは許可する。接続条件は要求元で確認する。
bool LucianActionController::CanBeginAction(State action) const
{
    return m_Character.m_Animation.HasState(GetActionAnimation(action));
}

// 取消窓までの実時間。0 は今すぐ、nullopt は該当する窓がないことを表す。
// 通常移動中は取消ではないため即時。動作中の許可先と時刻は JSON だけで決める。
std::optional<float> LucianActionController::GetCancelDelaySeconds(State target) const
{
    if (!IsExclusive(m_State)) return 0.0f;
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings) return std::nullopt;
    std::optional<float> earliest;
    for (const LucianActionCancelWindowSettings& window : settings->CancelWindows)
    {
        if (std::find(window.Targets.begin(), window.Targets.end(), target) == window.Targets.end()) continue;
        const std::optional<float> delay = GetCancelWindowDelaySeconds(window);
        if (delay && (!earliest || *delay < *earliest)) earliest = delay;
    }
    return earliest;
}

std::optional<float> LucianActionController::GetCancelWindowDelaySeconds(const LucianActionCancelWindowSettings& window) const
{
    float elapsed = 0.0f;
    float duration = 0.0f;
    if (!window.Phase)
    {
        const std::optional<float> total = GetTotalActionSeconds();
        const std::optional<float> progress = GetActionProgress();
        if (!total || !progress) return std::nullopt;
        duration = *total;
        elapsed = *progress * duration;
    }
    else
    {
        const LucianActionSettings* settings = GetCurrentSettings();
        if (!settings) return std::nullopt;
        bool currentReached = false;
        bool targetReached = false;
        float untilPhase = 0.0f;
        for (const LucianActionPhaseSettings& phase : settings->Phases)
        {
            if (phase.Name == m_Phase) currentReached = true;
            if (!currentReached) continue;
            const bool timed = phase.End == LucianPhaseEnd::Animation || phase.End == LucianPhaseEnd::Time;
            if (phase.Name == *window.Phase)
            {
                // 不定長の段階は全期間の許可だけ。到着前の接地時刻などは予測しない。
                if (!timed) return untilPhase;
                duration = GetPhaseDurationSeconds(phase);
                elapsed = (phase.Name == m_Phase) ? std::min(GetActionElapsedSeconds(), duration) : -untilPhase;
                targetReached = true;
                break;
            }
            if (!timed) return std::nullopt;
            const float remaining = GetPhaseDurationSeconds(phase) - ((phase.Name == m_Phase) ? GetActionElapsedSeconds() : 0.0f);
            untilPhase += std::max(0.0f, remaining);
        }
        if (!targetReached) return std::nullopt;
    }
    if (elapsed > window.EndProgress * duration + 1.0e-6f) return std::nullopt;
    return std::max(0.0f, window.StartProgress * duration - elapsed);
}

// 軽攻撃の入力で実際に始まる、または先行入力として保存される攻撃。どちらもできなければ nullopt。
std::optional<LucianActionController::State> LucianActionController::GetAttackInputTarget(const Vector3& direction) const
{
    if (!CanHandleActionInput(direction) || !m_Character.GetMovement().IsGrounded()) return std::nullopt;
    const std::optional<State> target = ResolveAttackTarget();
    return (target && CanOfferInput(*target, direction)) ? target : std::nullopt;
}

// 現在の状態から見た連段の次の攻撃。通常状態では A、C と重攻撃の後は続かない。揮刀でも収刀でも同じ。
std::optional<LucianActionController::State> LucianActionController::ResolveAttackTarget() const
{
    if (!IsExclusive(m_State)) return State::AttackA;
    static constexpr std::pair<State, State> kComboLinks[] =
    {
        {State::AttackA, State::AttackB},
        {State::AttackB, State::AttackC},
    };
    for (const auto& [from, to] : kComboLinks) if (from == m_State) return to;
    return std::nullopt;
}

// ===== 動作の開始 =====

// 表示を切り替えて動作を始める。表示側が切替を待つ場合は開始待ちとして保存し、false を返す。
bool LucianActionController::BeginAction(State action, const DirectX::SimpleMath::Vector3& direction)
{
    const Animation state = GetActionAnimation(action);
    if (!CanBeginAction(action)) return false;
    // 新しい合法な要求は開始待ちも置き換える。元の動作は正式開始まで継続する。
    CancelPendingAction();
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(action);
    if (!settings || settings->Phases.empty()) return false;
    m_Character.m_Playbacks[static_cast<std::size_t>(state)] = settings->Phases.front().Playback;
    m_Character.m_Animation.RefreshPlaybackSettings();
    AnimationTransitionSettings transition = m_Character.m_Animation.GetTransitionSettings(m_Character.m_Animation.GetState(), state);
    // 取消窓に入った要求をアニメーション側の Exit Time で遅らせない。混合方法は維持する。
    // 空中の動作は開始待ちを持てない（接地していない開始待ちは取り消す）ため、同じく即時に始める。
    if ((IsExclusive(m_State) && IsDash(action)) || IsAirAction(action))
        transition.StartMode = AnimationTransitionStartMode::Immediate;
    const bool started = (action != State::CombatIdle && m_Character.m_Animation.GetState() == state) ? m_Character.m_Animation.PlayStateImmediately(state) :
        m_Character.m_Animation.TransitionTo(state, transition);
    if (!started && m_Character.m_Animation.GetPendingState() != state) return false;
    // 開始時も開始待ちでも、前衝刺の Run 接続資格は要求した時点の Walk 状態で決める。
    if (IsDash(action)) m_DashCanStartRun = action == State::DashForward && !m_WalkRequested;
    if (!started)
    {
        m_PendingAction = PendingAction{m_State, action, direction, m_Phase};
        m_BufferedAction.reset();
        return false;
    }
    StartActionExecution(action, direction);
    return true;
}

// 正式に動作を切り替える。前の動作の判定を閉じ、時間・向き・入力の状態を新しい動作用に初期化する。
void LucianActionController::StartActionExecution(State action, const Vector3& direction)
{
    ExitCurrentAction();
    m_PendingAction.reset();
    ++m_ActionInstanceId;
    m_State = action;
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(action);
    m_Phase = (settings && !settings->Phases.empty()) ? settings->Phases.front().Name : ActionPhase::Main;
    m_PreviousMoveDirection = Vector3::Zero;
    if (action != State::DashForward) m_DashCanStartRun = false;
    if (IsAttack(action)) m_IsRunning = false;
    else if (action == State::RunTurn180) m_IsRunning = m_HasMoveInput && !m_WalkRequested;
    // 戦闘待機は表示の切替だけで、動作時間や先行入力は引き継ぐ。
    if (action == State::CombatIdle)
    {
        m_Character.SetMode(Mode::Combat);
        BeginActionEvents(true);
        return;
    }
    m_PhaseElapsedSeconds = 0.0f;
    // Time の動作は素材の開始位置によらず 0 秒から開始する。
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase && phase->End == LucianPhaseEnd::Animation)
    {
        const std::shared_ptr<const AnimationClip> clip = m_Character.m_Animation.GetClip(phase->Animation);
        if (clip && clip->TicksPerSecond > 0.0)
            m_PhaseElapsedSeconds = std::max(0.0f, m_Character.m_Animation.GetNormalizedTime() - phase->Playback.StartNormalizedTime) *
                static_cast<float>(clip->Duration / clip->TicksPerSecond);
    }
    m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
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
    else if (action == State::AttackC || IsHeavyAttack(action)) EnterSwordAttack(horizontal);
    BeginActionEvents(true);
}

// 揮刀から収刀へ進む。動作の全体進度と先行入力は引き継ぐ。
bool LucianActionController::EnterRecoveryPhase()
{
    return EnterPhase(1);
}

// ===== 先行入力と開始待ち =====

// 条件を満たす先行入力だけを保存し、前の入力を置き換える。条件を満たさない入力は無視し、前の入力を残す。
bool LucianActionController::QueueBufferedAction(State target, const Vector3& direction)
{
    const std::optional<BufferedAction> request = MakeBufferedAction(target, direction);
    if (!request) return false;
    CancelPendingAction();
    m_BufferedAction = request;
    return true;
}

// 先行入力を作る。保存はしないため、操作提示からも同じ条件で問い合わせられる。
std::optional<LucianActionController::BufferedAction> LucianActionController::MakeBufferedAction(State target, const Vector3& direction) const
{
    if (!CanHandleActionInput(direction)) return std::nullopt;
    float lifetime = 0.0f;
    if (target == State::AttackB || target == State::AttackC)
    {
        if (!m_Character.GetMovement().IsGrounded() || ResolveAttackTarget() != target) return std::nullopt;
        const LucianActionSettings* settings = GetCurrentSettings();
        if (!settings) return std::nullopt;
        lifetime = settings->ComboInputLeadSeconds;
    }
    else if (IsDash(target) || target == State::JumpStart)
    {
        if (IsDash(target) && (!m_Character.GetMovement().IsGrounded() || (target == State::DashForward && !HasDirection(direction)))) return std::nullopt;
        const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(target);
        if (!settings) return std::nullopt;
        lifetime = settings->InputBufferSeconds;
        // 着地時刻は予測しない。落下中のジャンプだけ、短い有効期限をそのまま使う。
        if (target == State::JumpStart && !m_Character.GetMovement().IsGrounded())
        {
            if (IsExclusive(m_State) || m_Character.GetMovement().GetVerticalVelocity() > 0.0f || lifetime <= 0.0f) return std::nullopt;
            return BufferedAction{target, direction, lifetime};
        }
    }
    else return std::nullopt;
    if (!m_Character.m_Animation.HasState(GetActionAnimation(target)) || lifetime <= 0.0f) return std::nullopt;
    const std::optional<float> delay = GetInputDelaySeconds(target);
    if (!delay || *delay > lifetime + 1.0e-6f) return std::nullopt;
    return BufferedAction{target, direction, lifetime};
}

// 保存した入力を受付窓に入った時点で開始する。開始または開始待ちになれば true。
bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || m_BufferedAction->RemainingSeconds < 0.0f) return false;
    const BufferedAction request = *m_BufferedAction;
    if (!CanStartAction(request.Target, request.Direction)) return false;
    const Result result = TryStart(request.Target, request.Direction);
    return result == Result::Started || result == Result::Pending;
}

// 開始待ちの動作を、表示の切替が始まった瞬間に正式な動作へ切り替える。
void LucianActionController::UpdatePendingAction()
{
    if (!m_PendingAction) return;
    const LucianActionController::PendingAction request = *m_PendingAction;
    LucianAnimationController& animation = m_Character.m_Animation;
    // 元の動作や段階が変わった・空中へ出た・入力が無効になった場合は、待つ理由がなくなる。
    if (m_State != request.Source || m_Phase != request.SourcePhase || !m_Character.IsAlive() ||
        !m_Character.GetMovement().IsGrounded() || !m_Character.IsInputEnabled() ||
        animation.GetPendingState() != GetActionAnimation(request.Target))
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

// 先行入力と開始待ちを両方捨てる。
void LucianActionController::ClearBufferedInput()
{
    m_BufferedAction.reset();
    CancelPendingAction();
}

// ===== 動作の終了と次の表示 =====

// 排他的な動作の終了判定。最後に保存した先行入力を、自然終了より先に確認する。
void LucianActionController::UpdateCompletion(const Input& input)
{
    if (m_PendingAction) return;
    if (TryConsumeBufferedAction()) return;
    if (!IsExclusive(m_State)) return;
    // 空中へ出た地上動作、または現在の段階とは別の表示へ切り替わった動作は終える。
    // 空中動作の段階は接地で進むため、空中にいることでは終えない。
    if ((!IsAirAction(m_State) && !m_Character.GetMovement().IsGrounded()) ||
        m_Character.m_Animation.GetState() != GetCurrentAnimation())
    {
        FinishAction();
        return;
    }
    switch (m_State)
    {
    case State::AttackA:
        if (IsInRecovery()) UpdateAttackARecovery(input);
        else UpdateAttackA();
        break;
    case State::AttackB:
        if (IsInRecovery()) UpdateAttackBRecovery(input);
        else UpdateAttackB();
        break;
    case State::AttackC: UpdateAttackC(); break;
    case State::HeavyAttack: UpdateHeavyAttack(); break;
    case State::DashForward:
    case State::DashBackward: UpdateDashCompletion(input); break;
    case State::RunTurn180: UpdateRunTurnCompletion(); break;
    default: break;
    }
}

// 動作を終えて通常状態へ戻す。先行入力と開始待ちも捨てる。
void LucianActionController::FinishAction()
{
    ExitCurrentAction();
    m_State = State::Locomotion;
    m_Phase = ActionPhase::Main;
    m_DashCanStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    ClearBufferedInput();
    m_AttackTurnProgress = 1.0f;
}

// 動作が終わった後に表示する状態。独自の終了先を持つ動作はそれを返し、他は地上の通常状態を返す。
LucianAnimationState LucianActionController::GetActionExitAnimation(LucianAnimationState ground) const
{
    if (m_State == State::AirHeavyAttack) return GetAirHeavyAttackExitAnimation();
    return ground;
}

// 次に表示する予定のアニメーションを予約し、終了時刻の手前から先行して混合できるようにする。
void LucianActionController::UpdateEarlyTransition(const Input& input)
{
    LucianAnimationController& animation = m_Character.m_Animation;
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    const bool moving = HasDirection(input.Direction);
    const bool run = !input.Walk && (input.Run || m_IsRunning ||
        (m_State == State::DashForward && m_DashCanStartRun));
    // 地上で動作が終わった後に表示する通常状態。
    const Animation ground = (!moving) ? (m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle) :
        input.Walk ? Animation::Walk : run ? Animation::Run : Animation::Jog;
    std::optional<Animation> next;
    if (m_PendingAction)
        next = GetActionAnimation(m_PendingAction->Target);
    else if (IsExclusive(m_State) && movement.IsGrounded())
    {
        // 有効な先行入力を自然終了より優先する。入力のない攻撃連段は予測しない。
        if (m_BufferedAction && m_BufferedAction->Target != State::JumpStart)
            next = GetActionAnimation(m_BufferedAction->Target);
        else if ((m_State == State::AttackA || m_State == State::AttackB) && !IsInRecovery())
        {
            // 先行表示も正式な段階切替と同じ動作設定を読む。
            const LucianActionSettings* settings = GetCurrentSettings();
            const LucianActionPhaseSettings* recovery = settings ? settings->FindPhase(ActionPhase::Recovery) : nullptr;
            if (recovery)
            {
                next = recovery->Animation;
                if (*next != animation.GetState())
                    m_Character.m_Playbacks[static_cast<std::size_t>(*next)] = recovery->Playback;
            }
        }
        else next = GetActionExitAnimation(ground);
    }
    else if (!movement.IsGrounded() && animation.GetState() == Animation::JumpStart)
        next = Animation::AirIdle;
    else if (movement.IsGrounded() && animation.GetState() == Animation::Land)
        next = ground;
    else if (animation.GetState() == Animation::CombatIdle && !moving && movement.IsGrounded())
        next = Animation::Idle;
    animation.PrepareEarlyTransition(next);
}

// ===== 状態と時間の問い合わせ =====

// 揮刀中の攻撃設定。収刀段階は攻撃ではないため nullptr。
const LucianActionSettings* LucianActionController::GetCurrentAttackSettings() const
{
    if (!IsInAttackSwing()) return nullptr;
    return m_Character.m_ActionSettings.Find(m_State);
}

const LucianActionSettings* LucianActionController::GetCurrentSettings() const
{
    if (IsExclusive(m_State) || m_State == State::DoubleJump) return m_Character.m_ActionSettings.Find(m_State);
    const LucianActionSettingsSet& settings = m_Character.m_ActionSettings;
    switch (m_Character.m_Animation.GetState())
    {
    case Animation::Walk: return &settings.Walk;
    case Animation::Jog: return &settings.Jog;
    case Animation::Run: return &settings.Run;
    case Animation::CombatIdle: return &settings.CombatIdle;
    case Animation::JumpStart: return &settings.JumpStart;
    case Animation::AirIdle: return &settings.AirIdle;
    case Animation::Land: return &settings.Land;
    default: return &settings.Idle;
    }
}

const LucianActionPhaseSettings* LucianActionController::GetCurrentPhaseSettings() const
{
    const LucianActionSettings* settings = GetCurrentSettings();
    return settings ? settings->FindPhase(m_Phase) : nullptr;
}

LucianAnimationState LucianActionController::GetActionAnimation(State action) const
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(action);
    return (settings && !settings->Phases.empty()) ? settings->Phases.front().Animation : Animation::Count;
}

LucianAnimationState LucianActionController::GetCurrentAnimation() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    return phase ? phase->Animation : Animation::Count;
}

// 素材の長さと再生範囲から実時間を求める。Time は定格姿勢でも進み続ける。
float LucianActionController::GetPhaseDurationSeconds(const LucianActionPhaseSettings& phase) const
{
    float seconds = phase.DurationSeconds;
    if (phase.End == LucianPhaseEnd::Animation)
    {
        const std::shared_ptr<const AnimationClip> clip = m_Character.m_Animation.GetClip(phase.Animation);
        if (!clip || clip->TicksPerSecond <= 0.0) return 0.0f;
        const float range = phase.Playback.HoldNormalizedTime - phase.Playback.StartNormalizedTime;
        const float clipSeconds = static_cast<float>(clip->Duration / clip->TicksPerSecond) * range;
        seconds = (seconds > 0.0f) ? std::min(seconds, clipSeconds) : clipSeconds;
    }
    return seconds / phase.Playback.PlaybackSpeed;
}

std::optional<float> LucianActionController::GetTotalActionSeconds() const
{
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings || settings->Phases.empty()) return std::nullopt;
    float total = 0.0f;
    for (const LucianActionPhaseSettings& phase : settings->Phases)
    {
        if (phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time) return std::nullopt;
        total += GetPhaseDurationSeconds(phase);
    }
    return (total > 0.0f) ? std::optional<float>(total) : std::nullopt;
}

std::optional<float> LucianActionController::GetActionProgress() const
{
    const std::optional<float> total = GetTotalActionSeconds();
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!total || !settings) return std::nullopt;
    float elapsed = 0.0f;
    for (const LucianActionPhaseSettings& phase : settings->Phases)
    {
        const float duration = GetPhaseDurationSeconds(phase);
        if (phase.Name == m_Phase)
        {
            elapsed += std::min(m_PhaseElapsedSeconds / phase.Playback.PlaybackSpeed, duration);
            break;
        }
        elapsed += duration;
    }
    return std::clamp(elapsed / *total, 0.0f, 1.0f);
}

bool LucianActionController::IsAttackComboReady() const
{
    const LucianActionSettings* settings = GetCurrentSettings();
    const std::optional<float> progress = GetActionProgress();
    return settings && progress && *progress + 1.0e-6f >= settings->ComboGate;
}

bool LucianActionController::IsMovementLocked() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (IsInRecovery() && phase)
        return GetActionElapsedSeconds() < std::max(0.0f, GetActionDurationSeconds() - phase->MoveCancelTailSeconds / phase->Playback.PlaybackSpeed);
    return IsExclusive(m_State);
}

float LucianActionController::GetActionElapsedSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    return phase ? m_PhaseElapsedSeconds / phase->Playback.PlaybackSpeed : 0.0f;
}

float LucianActionController::GetActionDurationSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    return phase ? GetPhaseDurationSeconds(*phase) : 0.0f;
}

bool LucianActionController::IsPhaseFinished() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return false;
    switch (phase->End)
    {
    case LucianPhaseEnd::Input: return false;
    case LucianPhaseEnd::Grounded: return m_Character.GetMovement().IsGrounded();
    case LucianPhaseEnd::TimeAndHold:
        return m_PhaseElapsedSeconds + 1.0e-6f >= phase->DurationSeconds && m_Character.m_Animation.IsAtHoldTime();
    default: return GetActionElapsedSeconds() + 1.0e-6f >= GetActionDurationSeconds();
    }
}

bool LucianActionController::EnterPhase(std::size_t index)
{
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings || index >= settings->Phases.size()) return false;
    const LucianActionPhaseSettings& phase = settings->Phases[index];
    LucianAnimationController& animation = m_Character.m_Animation;
    m_Character.m_Playbacks[static_cast<std::size_t>(phase.Animation)] = phase.Playback;
    animation.RefreshPlaybackSettings();
    const bool sameAnimation = animation.GetState() == phase.Animation;
    if (!sameAnimation)
    {
        AnimationTransitionSettings transition = animation.GetTransitionSettings(animation.GetState(), phase.Animation);
        // 段階の終了条件は成立済み。素材側の Exit Time で二度待たない。
        transition.StartMode = AnimationTransitionStartMode::Immediate;
        if (!animation.TransitionTo(phase.Animation, transition)) return false;
    }
    else
    {
        // 同じ素材は現在位置から継続する。段階の時計は独立して開始する。
        if (!animation.PlayStateImmediately(phase.Animation, animation.GetNormalizedTime())) return false;
    }
    if (phase.Name == LucianPhase::Recovery || phase.Name == LucianPhase::Landing) ExitCurrentAction();
    m_Phase = phase.Name;
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    if (!sameAnimation && phase.End == LucianPhaseEnd::Animation)
    {
        const std::shared_ptr<const AnimationClip> clip = animation.GetClip(phase.Animation);
        if (clip && clip->TicksPerSecond > 0.0)
            m_PhaseElapsedSeconds = std::max(0.0f, animation.GetNormalizedTime() - phase.Playback.StartNormalizedTime) *
                static_cast<float>(clip->Duration / clip->TicksPerSecond);
        m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
    }
    BeginActionEvents(false);
    // 段階の切替では入力枠を消さない。次の動作を開始するときだけ消費する。
    return true;
}

std::optional<float> LucianActionController::GetInputDelaySeconds(State target) const
{
    if (IsDash(target) || target == State::JumpStart) return GetCancelDelaySeconds(target);
    if ((target == State::AttackB || target == State::AttackC) && ResolveAttackTarget() == target)
    {
        const LucianActionSettings* settings = GetCurrentSettings();
        const std::optional<float> progress = GetActionProgress();
        const std::optional<float> total = GetTotalActionSeconds();
        if (settings && progress && total) return std::max(0.0f, (settings->ComboGate - *progress) * *total);
    }
    return std::nullopt;
}

bool LucianActionController::CanOfferInput(State target, const Vector3& direction) const
{
    return CanStartAction(target, direction) || MakeBufferedAction(target, direction).has_value();
}

bool LucianActionController::RequestInputAction(State target, const Vector3& direction)
{
    if (CanStartAction(target, direction))
    {
        const Result result = TryStart(target, direction);
        return result == Result::Started || result == Result::Pending;
    }
    return QueueBufferedAction(target, direction);
}
