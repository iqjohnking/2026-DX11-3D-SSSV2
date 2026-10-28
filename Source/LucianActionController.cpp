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

    bool IsDirectionPresent(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }

    // 動作が再生範囲を決める段階。入力待ちの待機・移動以外は、素材を動作の開始位置から再生する。
    bool IsActionStartUsed(const LucianActionPhaseSettings& phase)
    {
        return phase.End != LucianPhaseEnd::Input;
    }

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
void LucianActionController::HandleInput(const Input& input, float gameDeltaTime, float realDeltaTime)
{
    gameDeltaTime = (std::isfinite(gameDeltaTime) && gameDeltaTime > 0.0f) ? gameDeltaTime : 0.0f;
    realDeltaTime = (std::isfinite(realDeltaTime) && realDeltaTime > 0.0f) ? realDeltaTime : 0.0f;
    m_IsWalkRequested = input.IsWalkRequested;
    m_HasMoveInput = IsDirectionPresent(input.Direction);
    m_IsGroundJumpRequested = false;
    if (!m_Character.IsInputEnabled() || !m_HasMoveInput || m_IsWalkRequested)
    {
        m_IsRunning = false;
        m_CanDashStartRun = false;
    }
    m_RunDirectionMemorySeconds = std::max(m_RunDirectionMemorySeconds - realDeltaTime, 0.0f);
    if (!CanHandleActionInput(input.Direction))
    {
        ClearBufferedInput();
        return;
    }
    if (m_BufferedAction)
    {
        m_BufferedAction->RemainingSeconds -= gameDeltaTime;
        if (m_BufferedAction->RemainingSeconds < 0.0f)
        {
            m_BufferedAction.reset();
        }
    }
    if (input.IsAttackPressed || input.IsHeavyAttackPressed)
    {
        m_Character.SetMode(Mode::Combat);
    }
    // 同じフレームだけ閃避 > ジャンプ > 重攻撃 > 通常攻撃。次のフレームは新しい選択を優先する。
    if (input.IsDashPressed && RequestInputAction(IsDirectionPresent(input.Direction) ? State::DashForward : State::DashBackward, input.Direction)) return;
    if (input.IsJumpPressed)
    {
        if (!m_Character.GetMovement().IsGrounded() && RequestInputAction(State::DoubleJump, input.Direction)) return;
        if (RequestInputAction(State::JumpStart, input.Direction)) return;
    }
    if (input.IsHeavyAttackPressed && RequestInputAction(m_Character.GetMovement().IsGrounded() ? State::HeavyAttack : State::AirHeavyAttack, input.Direction)) return;
    if (input.IsAttackPressed)
    {
        const std::optional<State> target = GetAttackInputTarget(input.Direction);
        if (target && RequestInputAction(*target, input.Direction)) return;
    }
    if (!m_BufferedAction && IsDirectionPresent(input.Direction) && !input.IsWalkRequested)
    {
        TryStart(State::RunTurn180, input.Direction);
    }
}

// 開始待ちの確定 → 動作の終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング
// → 時間を進めた後の終了判定と、終了した動作から通常状態への切替 → 先行表示の予約。
void LucianActionController::Update(const Input& input, const StageCollisionData& collision, float deltaTime)
{
    deltaTime = (std::isfinite(deltaTime) && deltaTime > 0.0f) ? deltaTime : 0.0f;
    LucianAnimationController& animation = m_Character.m_Animation;
    UpdateHoldRelease(input);
    UpdateCompletion(input);
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!m_IsEventActionActive && phase && phase->Animation == animation.GetState())
    {
        BeginActionEvents(true);
    }
    m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
    if (phase)
    {
        m_PhaseElapsedSeconds += deltaTime;
    }
    Transform& transform = m_Character.GetTransform();
    const bool isPreviouslyTurning = m_State == State::RunTurn180;
    const Matrix worldBeforeMovement = isPreviouslyTurning ? transform.GetWorldMatrix() : Matrix::Identity;
    // 跳躍・着地の自然終了も、通常状態へ渡す前に末尾のイベントを処理する。
    const bool isSampleBeforeMovement = IsExclusive(m_State) || (phase && phase->End == LucianPhaseEnd::Animation);
    const float previousTime = animation.GetNormalizedTime();
    if (isSampleBeforeMovement)
    {
        animation.Update(deltaTime);
    }
    const float attackSpeed = (isSampleBeforeMovement && phase && IsInAttackSwing() && m_State != State::AirHeavyAttack && deltaTime > 0.0f) ?
        (AttackDistanceAt(animation.GetNormalizedTime(), *phase) - AttackDistanceAt(previousTime, *phase)) / deltaTime : 0.0f;
    // 動作時計で通過したイベントを処理してから移動する。接地・中断ではこの後に判定を閉じる。
    if (isSampleBeforeMovement)
    {
        DispatchActionEvents(m_PreviousPhaseSeconds);
    }
    const MovementInput movementInput = MakeMovementInput(input);
    ApplyMovement(deltaTime, collision, movementInput, attackSpeed);
    m_IsGroundJumpRequested = false;
    const bool isPhaseStartedAfterMovement = UpdateLocomotionState(deltaTime, movementInput);
    if (isPreviouslyTurning)
    {
        const Matrix correction = worldBeforeMovement * transform.GetWorldMatrix().Invert();
        if (animation.GetState() != Animation::RunTurn180)
        {
            animation.RebaseBlendSource(correction);
        }
        else
        {
            animation.RebaseEarlyBlendSource(correction);
        }
    }
    if (!isSampleBeforeMovement)
    {
        animation.Update(deltaTime);
        // 移動後に始まった跳躍・着地は、その動作の時計を今回の更新分だけ進める。
        if (isPhaseStartedAfterMovement)
        {
            if (const LucianActionPhaseSettings* currentPhase = GetCurrentPhaseSettings())
            {
                const float previousSeconds = m_PhaseElapsedSeconds;
                m_PhaseElapsedSeconds += deltaTime;
                m_PreviousPhaseSeconds = previousSeconds;
            }
        }
        DispatchActionEvents(m_PreviousPhaseSeconds);
    }
    // 時間を進めたフレームで窓を確認する。最後の入力を自然終了より先に消費する。
    const bool isPreviouslyExclusive = IsExclusive(m_State);
    UpdateCompletion(input);
    if (m_IsGroundJumpRequested)
    {
        m_Character.GetMovement().Update(transform, collision, m_Character.GetMovement().GetVelocity(), true, 0.0f);
        m_IsGroundJumpRequested = false;
        UpdateLocomotionState(0.0f, movementInput);
    }
    else if (isPreviouslyExclusive && !IsExclusive(m_State))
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
    return MovementInput{direction, IsDirectionPresent(direction), input.IsWalkRequested,
        m_Character.IsInputEnabled() && !input.IsWalkRequested && (input.IsRunRequested || m_IsRunning), IsMovementLocked(), m_IsGroundJumpRequested};
}

// ===== 外部からの要求 =====

// 動作の開始を要求する。始まれば Started、条件を満たさなければ Rejected を返す。
LucianActionController::Result LucianActionController::TryStart(State action, const Vector3& direction)
{
    if (!CanHandleActionInput(direction)) return Result::Rejected;
    // 予約済みで未実装の動作。入口だけを明示し、状態は変更しない。
    switch (action)
    {
    case State::PodGrab:
    case State::PodHold:
    case State::PodRelease:
    case State::SelfDestruct: return Result::NotImplemented;
    default: break;
    }
    if (!CanStartAction(action, direction)) return Result::Rejected;
    if (action == State::JumpStart)
    {
        if (IsExclusive(m_State))
        {
            FinishAction();
        }
        m_BufferedAction.reset();
        m_IsGroundJumpRequested = true;
        return Result::Started;
    }
    if (action == State::DoubleJump)
    {
        ClearBufferedInput();
        const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main);
        if (!phase) return Result::Rejected;
        m_Character.m_Playbacks[static_cast<std::size_t>(Animation::JumpStart)] = phase->Playback;
        // 同じ跳躍アニメーションの途中でも、先頭から混合し直す。上昇速度は移動側が次の更新で与える。
        if (!m_Character.m_Animation.RestartTransition(Animation::JumpStart, MakeTransition(Animation::JumpStart, phase)))
            return Result::Rejected;
        m_IsDoubleJumpRequested = true;
        m_HasUsedDoubleJump = true;
        m_State = State::DoubleJump;
        m_Phase = ActionPhase::Main;
        m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
        BeginActionEvents(true);
        return Result::Started;
    }
    return BeginAction(action, direction) ? Result::Started : Result::Rejected;
}

// 軽攻撃の入力。連段の受付時刻前なら先行入力として保存する。
void LucianActionController::RequestAttack(const Vector3& direction)
{
    if (!CanHandleActionInput(direction)) return;
    m_Character.SetMode(Mode::Combat);
    const std::optional<State> target = GetAttackInputTarget(direction);
    if (target)
    {
        RequestInputAction(*target, direction);
    }
}

// アニメーションプレビューの開始・終了時に、動作と移動の意図をすべて捨てる。
void LucianActionController::Cancel()
{
    m_Character.GetMovement().StopHorizontalMovement();
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_IsDoubleJumpRequested = false;
    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
}

// 被弾動作を伴う攻撃（ノックバック）による強制中断。動作・先行入力・開始待ちをすべて捨てる。
// ノックバック中は CanHandleActionInput が入力を拒否するため、終わるまで新しい動作は始まらない。
void LucianActionController::OnKnockback()
{
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_IsDoubleJumpRequested = false;
    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
}

// 死亡後は Dead に固定し、以後の要求をすべて拒否する。
void LucianActionController::OnDeath()
{
    EndActionEvents();
    m_Character.GetMovement().StopHorizontalMovement();
    ExitCurrentAction();
    ++m_PhaseSerial;
    m_Character.m_Animation.CancelEarlyTransition();
    m_State = State::Dead;
    m_IsRunning = false;
    m_CanDashStartRun = false;
    m_IsDoubleJumpRequested = false;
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
            !IsExclusive(m_State) && m_Character.m_Animation.HasAnimationClip(Animation::JumpStart);
    }
    if (action == State::HeavyAttack)
        return CanStartHeavyAttack() && CanBeginAction(action);
    if (action == State::AirHeavyAttack)
        return CanStartAirHeavyAttack() && m_Character.m_Animation.HasAnimationClip(Animation::AirHeavyAttack);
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
        if (target == State::DashForward && !IsDirectionPresent(direction)) return false;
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
    return m_Character.m_Animation.HasAnimationClip(GetActionAnimation(action));
}

// 取消窓までのゲーム時間。0 は今すぐ、nullopt は該当する窓がないことを表す。
// 通常移動中は取消ではないため即時。動作中の許可先と時刻は JSON だけで決める。
std::optional<float> LucianActionController::GetCancelDelaySeconds(State target) const
{
    if (!IsExclusive(m_State)) return 0.0f;
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings) return std::nullopt;
    std::optional<float> earliest;
    for (const LucianActionCancelWindowSettings& window : settings->CancelWindows)
    {
        if (std::find(window.Targets.begin(), window.Targets.end(), target) == window.Targets.end())
        {
            continue;
        }
        const std::optional<float> delay = GetCancelWindowDelaySeconds(window);
        if (delay && (!earliest || *delay < *earliest))
        {
            earliest = delay;
        }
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
        bool isCurrentReached = false;
        bool isTargetReached = false;
        float untilPhase = 0.0f;
        for (const LucianActionPhaseSettings& phase : settings->Phases)
        {
            if (phase.Name == m_Phase)
            {
                isCurrentReached = true;
            }
            if (!isCurrentReached)
            {
                continue;
            }
            const bool isTimed = phase.End == LucianPhaseEnd::Animation || phase.End == LucianPhaseEnd::Time;
            if (phase.Name == *window.Phase)
            {
                // 不定長の段階は全期間の許可だけ。到着前の接地時刻などは予測しない。
                if (!isTimed) return untilPhase;
                duration = GetPhaseDurationSeconds(phase);
                elapsed = (phase.Name == m_Phase) ? std::min(GetActionElapsedSeconds(), duration) : -untilPhase;
                isTargetReached = true;
                break;
            }
            if (!isTimed) return std::nullopt;
            const float remaining = GetPhaseDurationSeconds(phase) - ((phase.Name == m_Phase) ? GetActionElapsedSeconds() : 0.0f);
            untilPhase += std::max(0.0f, remaining);
        }
        if (!isTargetReached) return std::nullopt;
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

// 表示を切り替えて動作を始める。開始の時機は動作側が決め、転場は混合方法だけを与える。
bool LucianActionController::BeginAction(State action, const DirectX::SimpleMath::Vector3& direction)
{
    const Animation state = GetActionAnimation(action);
    if (!CanBeginAction(action)) return false;
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(action);
    if (!settings || settings->Phases.empty()) return false;
    const LucianActionPhaseSettings& phase = settings->Phases.front();
    m_Character.m_Playbacks[static_cast<std::size_t>(state)] = phase.Playback;
    m_Character.m_Animation.RefreshPlaybackSettings();
    const bool isStarted = (action != State::CombatIdle && m_Character.m_Animation.GetState() == state) ? m_Character.m_Animation.PlayStateImmediately(state) :
        m_Character.m_Animation.TransitionTo(state, MakeTransition(state, &phase));
    if (!isStarted) return false;
    // 前衝刺の Run 接続資格は、要求した時点の Walk 状態で決める。
    if (IsDash(action))
    {
        m_CanDashStartRun = action == State::DashForward && !m_IsWalkRequested;
    }
    StartActionExecution(action, direction);
    return true;
}

// 正式な転場の設定。動作時計を持つ段階へ移るときは、開始位置を動作の再生範囲で決める。
// 転場の Target Start は待機・移動など、動作時計を持たない表示にだけ使う。
AnimationTransitionSettings LucianActionController::MakeTransition(Animation to, const LucianActionPhaseSettings* phase) const
{
    const LucianAnimationController& animation = m_Character.m_Animation;
    AnimationTransitionSettings transition = animation.GetTransitionSettings(animation.GetState(), to);
    if (phase && IsActionStartUsed(*phase))
    {
        transition.TargetStartNormalizedTime = phase->Playback.StartNormalizedTime;
    }
    return transition;
}

// 正式に動作を切り替える。前の動作の判定を閉じ、時間・向き・入力の状態を新しい動作用に初期化する。
void LucianActionController::StartActionExecution(State action, const Vector3& direction)
{
    ExitCurrentAction();
    ++m_ActionInstanceId;
    m_ChargeLevel.reset();
    m_HoldReleaseSeconds.reset();
    m_State = action;
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(action);
    m_Phase = (settings && !settings->Phases.empty()) ? settings->Phases.front().Name : ActionPhase::Main;
    m_PreviousMoveDirection = Vector3::Zero;
    if (action != State::DashForward)
    {
        m_CanDashStartRun = false;
    }
    if (IsAttack(action))
    {
        m_IsRunning = false;
    }
    else if (action == State::RunTurn180)
    {
        m_IsRunning = m_HasMoveInput && !m_IsWalkRequested;
    }
    // 戦闘待機は表示の切替だけで、動作時間や先行入力は引き継ぐ。
    if (action == State::CombatIdle)
    {
        m_Character.SetMode(Mode::Combat);
        BeginActionEvents(true);
        return;
    }
    // 素材は動作の再生範囲の先頭から始まるため、動作時計も常に 0 秒から始める。
    m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
    m_BufferedAction.reset();
    m_RunDirectionMemorySeconds = 0.0f;
    m_AttackTurnProgress = 1.0f;
    m_ActionStartYaw = m_Character.GetTransform().GetRotation().y;
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (horizontal.LengthSquared() > 1.0e-6f)
    {
        horizontal.Normalize();
    }
    if (IsDash(action))
    {
        EnterDash(horizontal);
    }
    else if (action == State::AttackA)
    {
        EnterAttackA();
    }
    else if (action == State::AttackB)
    {
        EnterAttackB(horizontal);
    }
    else if (action == State::AttackC || IsHeavyAttack(action))
    {
        EnterSwordAttack(horizontal);
    }
    BeginActionEvents(true);
}

// 揮刀から収刀へ進む。動作の全体進度と先行入力は引き継ぐ。
bool LucianActionController::EnterRecoveryPhase()
{
    return EnterPhase(1);
}

// ===== 先行入力 =====

// 条件を満たす先行入力だけを保存し、前の入力を置き換える。条件を満たさない入力は無視し、前の入力を残す。
bool LucianActionController::QueueBufferedAction(State target, const Vector3& direction)
{
    const std::optional<BufferedAction> request = MakeBufferedAction(target, direction);
    if (!request) return false;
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
        if (IsDash(target) && (!m_Character.GetMovement().IsGrounded() || (target == State::DashForward && !IsDirectionPresent(direction)))) return std::nullopt;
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
    if (!m_Character.m_Animation.HasAnimationClip(GetActionAnimation(target)) || lifetime <= 0.0f) return std::nullopt;
    const std::optional<float> delay = GetInputDelaySeconds(target);
    if (!delay || *delay > lifetime + 1.0e-6f) return std::nullopt;
    return BufferedAction{target, direction, lifetime};
}

// 保存した入力を受付窓に入った時点で開始する。開始すれば true。
bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || m_BufferedAction->RemainingSeconds < 0.0f) return false;
    const BufferedAction request = *m_BufferedAction;
    if (!CanStartAction(request.Target, request.Direction)) return false;
    return TryStart(request.Target, request.Direction) == Result::Started;
}

void LucianActionController::ClearBufferedInput()
{
    m_BufferedAction.reset();
}

// ===== 動作の終了と次の表示 =====

// 排他的な動作の終了判定。最後に保存した先行入力を、自然終了より先に確認する。
void LucianActionController::UpdateCompletion(const Input& input)
{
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
        if (IsInRecovery())
        {
            UpdateAttackARecovery(input);
        }
        else
        {
            UpdateAttackA();
        }
        break;
    case State::AttackB:
        if (IsInRecovery())
        {
            UpdateAttackBRecovery(input);
        }
        else
        {
            UpdateAttackB();
        }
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
    EndActionEvents();
    ExitCurrentAction();
    // 動作の段階が終わったことを、段階に属する効果へ伝える。
    ++m_PhaseSerial;
    m_State = State::Locomotion;
    m_Phase = ActionPhase::Main;
    m_CanDashStartRun = false;
    m_PreviousMoveDirection = Vector3::Zero;
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    m_ChargeLevel.reset();
    m_HoldReleaseSeconds.reset();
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
    const bool isMoving = IsDirectionPresent(input.Direction);
    const bool isRun = !input.IsWalkRequested && (input.IsRunRequested || m_IsRunning ||
        (m_State == State::DashForward && m_CanDashStartRun));
    // 地上で動作が終わった後に表示する通常状態。
    const Animation ground = (!isMoving) ? (m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle) :
        input.IsWalkRequested ? Animation::Walk : isRun ? Animation::Run : Animation::Jog;
    std::optional<Animation> next;
    // 次が動作の段階なら、先行表示も正式な開始と同じ再生範囲の先頭から始める。
    const LucianActionPhaseSettings* nextPhase = nullptr;
    if (IsExclusive(m_State) && movement.IsGrounded())
    {
        // 有効な先行入力を自然終了より優先する。入力のない攻撃連段は予測しない。
        if (m_BufferedAction && m_BufferedAction->Target != State::JumpStart)
        {
            next = GetActionAnimation(m_BufferedAction->Target);
            const LucianActionSettings* target = m_Character.m_ActionSettings.Find(m_BufferedAction->Target);
            if (target && !target->Phases.empty())
            {
                nextPhase = &target->Phases.front();
            }
        }
        else if ((m_State == State::AttackA || m_State == State::AttackB) && !IsInRecovery())
        {
            // 先行表示も正式な段階切替と同じ動作設定を読む。
            const LucianActionSettings* settings = GetCurrentSettings();
            if (const LucianActionPhaseSettings* recovery = settings ? settings->FindPhase(ActionPhase::Recovery) : nullptr)
            {
                next = recovery->Animation;
                nextPhase = recovery;
                if (*next != animation.GetState())
                {
                    m_Character.m_Playbacks[static_cast<std::size_t>(*next)] = recovery->Playback;
                }
            }
        }
        else
        {
            next = GetActionExitAnimation(ground);
        }
    }
    else if (!movement.IsGrounded() && animation.GetState() == Animation::JumpStart)
    {
        next = Animation::AirIdle;
    }
    else if (movement.IsGrounded() && animation.GetState() == Animation::Land)
    {
        next = ground;
    }
    else if (animation.GetState() == Animation::CombatIdle && !isMoving && movement.IsGrounded())
    {
        next = Animation::Idle;
    }
    std::optional<float> targetStart;
    if (nextPhase && IsActionStartUsed(*nextPhase))
    {
        targetStart = nextPhase->Playback.StartNormalizedTime;
    }
    animation.PrepareEarlyTransition(next, targetStart);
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

// 段階のゲーム時間の長さ。Time などは DurationSeconds そのもので、素材が停止しても進み続ける。
// Animation は再生範囲を再生速度で割った長さで、DurationSeconds があればそれを上限にする。
float LucianActionController::GetPhaseDurationSeconds(const LucianActionPhaseSettings& phase) const
{
    if (phase.End != LucianPhaseEnd::Animation) return phase.DurationSeconds;
    const std::shared_ptr<const AnimationClip> clip = m_Character.m_Animation.GetClip(phase.Animation);
    if (!clip || clip->TicksPerSecond <= 0.0) return 0.0f;
    return phase.GetDurationSeconds(static_cast<float>(clip->Duration / clip->TicksPerSecond));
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
            elapsed += std::min(m_PhaseElapsedSeconds, duration);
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
        return GetActionElapsedSeconds() < std::max(0.0f, GetActionDurationSeconds() - phase->MoveCancelTailSeconds);
    return IsExclusive(m_State);
}

float LucianActionController::GetActionElapsedSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    return phase ? m_PhaseElapsedSeconds : 0.0f;
}

float LucianActionController::GetActionDurationSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    return phase ? GetPhaseDurationSeconds(*phase) : 0.0f;
}

// Hold 段階を続ける入力。動作を始めたボタンが押され続けている間だけ true。
// Hold 段階を持てる動作は LucianActionSettingsSet::IsValid が限定する。Hold を許す動作を増やすときは、ここにその動作のボタンを追加する。
bool LucianActionController::IsHoldInputHeld(const Input& input) const
{
    switch (m_State)
    {
    case State::HeavyAttack: return input.IsHeavyAttackHeld;
    default: return false;
    }
}

// Hold 段階で初めてボタンを放した時刻を記録する。放した後は押し直しても溜めを再開しない。
void LucianActionController::UpdateHoldRelease(const Input& input)
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase || phase->End != LucianPhaseEnd::Hold || m_HoldReleaseSeconds || IsHoldInputHeld(input)) return;
    m_HoldReleaseSeconds = m_PhaseElapsedSeconds;
}

const AttackSettings* LucianActionController::GetActiveAttack() const
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_State);
    if (!settings) return nullptr;
    if (m_ChargeLevel && *m_ChargeLevel < settings->ChargeLevels.size()) return &settings->ChargeLevels[*m_ChargeLevel].Attack;
    return &settings->Attack;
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
    // 早く放しても、停止位置までの前段は再生してから次へ進む。
    case LucianPhaseEnd::Hold: return m_HoldReleaseSeconds && m_Character.m_Animation.IsAtHoldTime();
    default: return GetActionElapsedSeconds() + 1.0e-6f >= GetActionDurationSeconds();
    }
}

bool LucianActionController::EnterPhase(std::size_t index)
{
    const LucianActionSettings* settings = GetCurrentSettings();
    if (!settings || index >= settings->Phases.size()) return false;
    // Hold 段階でボタンを押していた時間で、以降の攻撃に使う溜め段階を決める。
    // 放した後に停止位置まで再生した時間は含めない。
    if (const LucianActionPhaseSettings* current = GetCurrentPhaseSettings(); current && current->End == LucianPhaseEnd::Hold)
    {
        const float heldSeconds = m_HoldReleaseSeconds.value_or(GetActionElapsedSeconds());
        m_ChargeLevel.reset();
        for (std::size_t i = 0; i < settings->ChargeLevels.size(); ++i)
            if (heldSeconds + 1.0e-6f >= settings->ChargeLevels[i].MinSeconds)
            {
                m_ChargeLevel = i;
            }
    }
    const LucianActionPhaseSettings& phase = settings->Phases[index];
    LucianAnimationController& animation = m_Character.m_Animation;
    m_Character.m_Playbacks[static_cast<std::size_t>(phase.Animation)] = phase.Playback;
    animation.RefreshPlaybackSettings();
    const bool isSameAnimation = animation.GetState() == phase.Animation;
    if (!isSameAnimation)
    {
        if (!animation.TransitionTo(phase.Animation, MakeTransition(phase.Animation, &phase))) return false;
    }
    else
    {
        // 同じアニメーションは再生と混合を継続し、古い先行表示だけを戻す。
        animation.CancelEarlyTransition();
    }
    if (phase.Name == LucianPhase::Recovery || phase.Name == LucianPhase::Landing)
    {
        ExitCurrentAction();
    }
    m_Phase = phase.Name;
    m_HoldReleaseSeconds.reset();
    // 別素材は再生範囲の先頭から始まる。同じ素材の継続でも、段階の時計は 0 秒から数える。
    m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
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
    if (CanStartAction(target, direction)) return TryStart(target, direction) == Result::Started;
    return QueueBufferedAction(target, direction);
}
