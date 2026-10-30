#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "LucianCharacter.h"

// 状態の switch で扱いを決めていない値があればビルドを止める（default を書かない switch が対象）。
// 動作を増やしたときに、開始条件や更新の書き漏れを防ぐ。
#pragma warning(error: 4062)

// 処理の流れ（全体図は README「Lucian 動作控制器」節の「閱讀地圖」）：
//   HandleInput … 当フレームの入力を、現在の状態の接続規則（JSON）に当て、開始か先行入力の保存をする。
//   Update      … 動作の終了判定 → 移動 → 通常状態 → 時間を進めた後の終了判定 → 次の表示の予約。
// 動作ごとの細かい処理（攻撃・閃避・旋回・移動）は LucianAction_*.cpp に置く。

namespace
{
    using State = LucianActionController::State;
    using Animation = LucianAnimationState;
    using Mode = LucianCharacter::Mode;
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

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

// 入力を動作要求へ変換する。どの入力でどの動作へ移れるか、その優先順は接続規則の並び順だけで決まる。
// 最初に始まった（または先行入力として保存された）規則で、このフレームの入力の処理を終える。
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
        // 被弾・プレビュー中は先行入力も押し続けも引き継がない。操作が戻ってから数え直す。
        ClearBufferedInput();
        m_TransitionHoldList = nullptr;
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
    UpdateTransitionHoldSeconds(input, gameDeltaTime);
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitions();
    for (std::size_t index = 0; index < rules.size(); ++index)
        if (TryTransition(rules[index], index, input)) return;
}

// 先行入力の消費と動作の終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング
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
    const float attackSpeed = (isSampleBeforeMovement && phase && IsInAttackSwing() && !IsAirAction(m_State) && deltaTime > 0.0f) ?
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
        if (isPhaseStartedAfterMovement && GetCurrentPhaseSettings())
        {
            m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
            m_PhaseElapsedSeconds += deltaTime;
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

// 外部からの開始要求。現在の状態の規則に、この動作へ今すぐ移れる行があるときだけ始める。
// 始まれば Started、条件を満たさなければ Rejected を返す。
LucianActionController::Result LucianActionController::TryStart(State action, const Vector3& direction)
{
    // 予約済みで未実装の動作。入口だけを明示し、状態は変更しない。
    switch (action)
    {
    case State::SelfDestruct: return CanHandleActionInput(direction) ? Result::NotImplemented : Result::Rejected;
    default: break;
    }
    for (const LucianTransitionRule& rule : GetCurrentTransitions())
    {
        if (rule.Target != action || !AreTransitionConditionsMet(rule, direction))
        {
            continue;
        }
        const std::optional<float> delay = GetTransitionDelaySeconds(rule);
        if (delay && *delay <= 1.0e-6f && CanStartAction(action, direction))
        {
            return BeginAction(action, direction) ? Result::Started : Result::Rejected;
        }
    }
    return Result::Rejected;
}

// 軽攻撃の要求（ボタン以外から）。軽攻撃を押したのと同じく、軽攻撃の規則だけを試す。
void LucianActionController::RequestAttack(const Vector3& direction)
{
    if (!CanHandleActionInput(direction)) return;
    m_Character.SetMode(Mode::Combat);
    Input input;
    input.Direction = direction;
    input.IsAttackPressed = true;
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitions();
    for (std::size_t index = 0; index < rules.size(); ++index)
        if (rules[index].Input == LucianTransitionInput::AttackPressed && TryTransition(rules[index], index, input)) return;
}

// アニメーションプレビューの開始・終了時に、動作と移動の意図をすべて捨てる。
// ノックバックと同じ中断に加えて、水平移動も止める。
void LucianActionController::Cancel()
{
    m_Character.GetMovement().StopHorizontalMovement();
    OnKnockback();
}

// 被弾動作を伴う攻撃（ノックバック）による強制中断。動作・先行入力・先行表示をすべて捨てる。
// ノックバック中は CanHandleActionInput が入力を拒否するため、終わるまで新しい動作は始まらない。
void LucianActionController::OnKnockback()
{
    m_Character.m_Animation.CancelEarlyTransition();
    FinishAction();
    m_IsDoubleJumpRequested = false;
    m_IsAirAttackHopRequested = false;
    m_IsRunning = false;
    m_RunDirectionMemorySeconds = 0.0f;
    m_LocomotionSpeed = 0.0f;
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
    m_IsAirAttackHopRequested = false;
    m_LocomotionSpeed = 0.0f;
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

// 移り先の動作が自身で持つ開始条件。いつ・どの入力で・どんな条件で移れるかは接続規則が決める。
// 新規入力・先行入力・操作提示で同じ条件を使う。
bool LucianActionController::CanStartAction(State targetState, const Vector3& direction) const
{
    // 移り先にできない状態（通常状態・未実装）は、総表の IsTransitionTarget で一括して断る。
    if (!CanHandleActionInput(direction) || !LucianActionTable::GetState(targetState).IsTransitionTarget) return false;
    const bool isGrounded = m_Character.GetMovement().IsGrounded();
    switch (targetState)
    {
    // 地上の跳躍は接地中だけ。空中で押した入力は、規則の bufferSeconds の間だけ着地まで覚えておける。
    case State::JumpStart: return isGrounded;
    // ノックバック中は CanHandleActionInput が拒否するため、空中ジャンプの回数も消費しない。
    case State::DoubleJump: return !isGrounded && !m_HasUsedDoubleJump;
    // 走行中に移動方向を大きく反転したときだけ。先行入力が残っている間は始めない。
    case State::RunTurn180: return !m_BufferedAction && CanStartRunTurn(direction);
    // 規則の条件だけで始められる動作。
    case State::DashForward:
    case State::DashBackward:
    case State::AttackA:
    case State::AttackB:
    case State::AttackC:
    case State::HeavyAttack:
    case State::AirHeavyAttack:
    case State::AirAttack:
    case State::SpinAttack:
    case State::PodHold: return true;
    // 総表で移り先にしていない状態。上の確認でここには来ない。SelfDestruct は未実装。
    case State::Locomotion:
    case State::CombatIdle:
    case State::Airborne:
    case State::Landing:
    case State::SelfDestruct:
    case State::Dead:
    case State::Count: return false;
    }
    return false;
}

// ===== 接続規則 =====

// 現在の状態で試す規則。自身で終わりを決める動作はその動作の規則、それ以外は通常状態の規則。
const std::vector<LucianTransitionRule>& LucianActionController::GetCurrentTransitions() const
{
    static const std::vector<LucianTransitionRule> kNoTransitions;
    if (!IsExclusive(m_State)) return m_Character.m_ActionSettings.FreeTransitions;
    const LucianActionSettings* settings = GetCurrentSettings();
    return settings ? settings->Transitions : kNoTransitions;
}

bool LucianActionController::IsTransitionInputActive(const LucianTransitionRule& rule, const Input& input)
{
    switch (rule.Input)
    {
    case LucianTransitionInput::AttackPressed: return input.IsAttackPressed;
    case LucianTransitionInput::AttackHeld: return input.IsAttackHeld;
    case LucianTransitionInput::HeavyAttackPressed: return input.IsHeavyAttackPressed;
    case LucianTransitionInput::JumpPressed: return input.IsJumpPressed;
    case LucianTransitionInput::JumpHeld: return input.IsJumpHeld;
    case LucianTransitionInput::DashPressed: return input.IsDashPressed;
    case LucianTransitionInput::Move: return IsDirectionPresent(input.Direction) && !input.IsWalkRequested;
    }
    return false;
}

// 接地と方向の条件。未指定の条件は問わない。
bool LucianActionController::AreTransitionConditionsMet(const LucianTransitionRule& rule, const Vector3& direction) const
{
    if (rule.IsGrounded && *rule.IsGrounded != m_Character.GetMovement().IsGrounded()) return false;
    if (rule.HasDirection && *rule.HasDirection != IsDirectionPresent(direction)) return false;
    return true;
}

// 規則の範囲が開くまでのゲーム時間。0 は今すぐ、nullopt は範囲を過ぎたか届かないことを表す。
// 通常状態の規則は動作の時計を持たないため常に今すぐ。
std::optional<float> LucianActionController::GetTransitionDelaySeconds(const LucianTransitionRule& rule) const
{
    if (!IsExclusive(m_State)) return 0.0f;
    return GetWindowDelaySeconds(rule.Window);
}

std::optional<float> LucianActionController::GetWindowDelaySeconds(const LucianActionWindowSettings& window) const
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

// 規則の入力と条件が成り立つとき、範囲が開いていれば移り、まだなら先行入力として保存する。どちらかをしたら true。
bool LucianActionController::TryTransition(const LucianTransitionRule& rule, std::size_t ruleIndex, const Input& input)
{
    if (!IsTransitionInputActive(rule, input) || !AreTransitionConditionsMet(rule, input.Direction)) return false;
    // 押下秒数は HandleInput で数えた一覧のもの。同じ更新で別の動作へ移った後は、まだ数えていないため成立しない。
    if (rule.HoldSeconds > 0.0f &&
        (m_TransitionHoldList != &GetCurrentTransitions() || ruleIndex >= m_TransitionHoldSeconds.size() ||
            m_TransitionHoldSeconds[ruleIndex] + 1.0e-6f < rule.HoldSeconds)) return false;
    const std::optional<float> delay = GetTransitionDelaySeconds(rule);
    if (!delay) return false;
    if (*delay <= 1.0e-6f && CanStartAction(rule.Target, input.Direction))
    {
        return BeginAction(rule.Target, input.Direction);
    }
    // 範囲が開くまでの時間が保存秒数以内なら覚えておき、開いた最初の更新で始める。前の先行入力は置き換える。
    if (rule.BufferSeconds <= 0.0f || *delay > rule.BufferSeconds + 1.0e-6f ||
        !m_Character.m_Animation.HasAnimationClip(GetActionAnimation(rule.Target))) return false;
    m_BufferedAction = BufferedAction{rule, input.Direction, rule.BufferSeconds};
    return true;
}

// 押し続けの規則ごとに、規則の入力と条件が成り立っている間だけ押下秒数を数える。外れたら 0 へ戻す。
// 規則の一覧が変わった（別の動作に移った）ときも数え直すため、動作を終えた後は押し直さなくても改めて数える。
void LucianActionController::UpdateTransitionHoldSeconds(const Input& input, float deltaTime)
{
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitions();
    if (m_TransitionHoldList != &rules || m_TransitionHoldSeconds.size() != rules.size())
    {
        m_TransitionHoldList = &rules;
        m_TransitionHoldSeconds.assign(rules.size(), 0.0f);
    }
    for (std::size_t index = 0; index < rules.size(); ++index)
    {
        const LucianTransitionRule& rule = rules[index];
        if (rule.HoldSeconds <= 0.0f)
        {
            continue;
        }
        const bool isActive = IsTransitionInputActive(rule, input) && AreTransitionConditionsMet(rule, input.Direction);
        m_TransitionHoldSeconds[index] = isActive ? m_TransitionHoldSeconds[index] + deltaTime : 0.0f;
    }
}

// ===== 動作の開始 =====

// 開始条件を確認済みの動作を始める。地上ジャンプは移動側へ要求するだけ、二段ジャンプは跳躍表示を再始動する。
// それ以外は表示を切り替えてから、前の動作の判定を閉じ、時間・向き・入力の状態を新しい動作用に初期化する。
bool LucianActionController::BeginAction(State action, const Vector3& direction)
{
    if (action == State::JumpStart)
    {
        if (IsExclusive(m_State))
        {
            FinishAction();
        }
        m_BufferedAction.reset();
        m_IsGroundJumpRequested = true;
        return true;
    }
    if (action == State::DoubleJump)
    {
        ClearBufferedInput();
        const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main);
        if (!phase) return false;
        m_Character.m_Playbacks[static_cast<std::size_t>(Animation::JumpStart)] = phase->Playback;
        // 同じ跳躍アニメーションの途中でも、先頭から混合し直す。上昇速度は移動側が次の更新で与える。
        if (!m_Character.m_Animation.RestartTransition(Animation::JumpStart, MakeTransition(Animation::JumpStart, phase)))
        {
            return false;
        }
        m_IsDoubleJumpRequested = true;
        m_HasUsedDoubleJump = true;
        m_State = State::DoubleJump;
        m_Phase = ActionPhase::Main;
        m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
        BeginActionEvents(true);
        return true;
    }

    // 開始の時機は動作側が決め、転場は混合方法だけを与える。
    const Animation state = GetActionAnimation(action);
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

    ExitCurrentAction();
    ++m_ActionInstanceId;
    m_ChargeLevel.reset();
    m_HoldReleaseSeconds.reset();
    m_State = action;
    m_Phase = phase.Name;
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
        return true;
    }
    // 素材は動作の再生範囲の先頭から始まるため、動作時計も常に 0 秒から始める。
    m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
    m_BufferedAction.reset();
    m_RunDirectionMemorySeconds = 0.0f;
    m_AttackTurnProgress = 1.0f;
    m_ActionStartYaw = m_Character.GetTransform().GetRotation().y;
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (IsDirectionPresent(horizontal))
    {
        horizontal.Normalize();
    }
    if (IsDash(action))
    {
        EnterDash(horizontal);
    }
    else if (IsAttack(action))
    {
        // A と空中攻撃は入力方向へ振り向かない。空中攻撃の向きは回転が決める。
        EnterSwordAttack((action == State::AttackA || action == State::AirAttack) ? Vector3::Zero : horizontal);
    }
    if (action == State::AirAttack)
    {
        m_IsAirAttackHopRequested = true;
    }
    BeginActionEvents(true);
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

// ===== 先行入力 =====

// 保存した入力を、規則の範囲が開いた時点で開始する。開始すれば true。
bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction || m_BufferedAction->RemainingSeconds < 0.0f) return false;
    const BufferedAction request = *m_BufferedAction;
    if (!AreTransitionConditionsMet(request.Rule, request.Direction)) return false;
    const std::optional<float> delay = GetTransitionDelaySeconds(request.Rule);
    if (!delay || *delay > 1.0e-6f || !CanStartAction(request.Rule.Target, request.Direction)) return false;
    return BeginAction(request.Rule.Target, request.Direction);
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
    // 押し続けの規則（揮刀の終わりの回転派生など）は、段階を進める前にここで動作の時計に当てる。
    // 押した瞬間の規則は HandleInput で一度だけ試し、ここでは繰り返さない。
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitions();
    for (std::size_t index = 0; index < rules.size(); ++index)
    {
        const LucianTransitionInput ruleInput = rules[index].Input;
        const bool isHeld = ruleInput == LucianTransitionInput::AttackHeld || ruleInput == LucianTransitionInput::JumpHeld;
        if (isHeld && TryTransition(rules[index], index, input)) return;
    }
    switch (m_State)
    {
    case State::AttackA: UpdateAttackA(input); break;
    case State::AttackB: UpdateAttackB(input); break;
    case State::AttackC: UpdateAttackC(); break;
    case State::HeavyAttack: UpdateHeavyAttack(); break;
    case State::DashForward:
    case State::DashBackward: UpdateDashCompletion(input); break;
    case State::RunTurn180: UpdateRunTurnCompletion(); break;
    case State::AirAttack: UpdateAirAttack(input); break;
    case State::SpinAttack: UpdateSpinAttack(); break;
    case State::PodHold: UpdatePodHold(input); break;
    // 段階と接地は UpdateLocomotionState の UpdateAirHeavyAttack が進める。
    case State::AirHeavyAttack: break;
    // 排他でない状態は、上の IsExclusive の確認でここまで来ない。
    case State::Locomotion:
    case State::CombatIdle:
    case State::JumpStart:
    case State::Airborne:
    case State::Landing:
    case State::DoubleJump:
    case State::SelfDestruct:
    case State::Dead:
    case State::Count: break;
    }
}

// 動作を終えて通常状態へ戻す。先行入力も捨てる。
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
        if (m_BufferedAction && m_BufferedAction->Rule.Target != State::JumpStart)
        {
            next = GetActionAnimation(m_BufferedAction->Rule.Target);
            const LucianActionSettings* target = m_Character.m_ActionSettings.Find(m_BufferedAction->Rule.Target);
            if (target && !target->Phases.empty())
            {
                nextPhase = &target->Phases.front();
            }
        }
        else if (input.IsAttackHeld && (m_State == State::AttackA || m_State == State::AttackB || m_State == State::AttackC) && !IsInRecovery())
        {
            // 押し続けていれば揮刀の後は回転派生へ移るため、収刀・待機ではなくその姿勢を先行表示する。
            const LucianActionSettings& spin = m_Character.m_ActionSettings.SpinAttack;
            next = GetActionAnimation(State::SpinAttack);
            nextPhase = spin.Phases.empty() ? nullptr : &spin.Phases.front();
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
            // 空中重攻撃は着地後、移動入力に関係なく戦闘待機へ移る。他は地上の通常状態。
            next = (m_State == State::AirHeavyAttack) ? Animation::CombatIdle : ground;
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
    if (IsExclusive(m_State) || m_State == State::DoubleJump)
    {
        return m_Character.m_ActionSettings.Find(m_State);
    }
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
    if (phase.End != LucianPhaseEnd::Animation)
    {
        return phase.DurationSeconds;
    }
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

bool LucianActionController::IsMovementLocked() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (IsInRecovery() && phase)
    {
        return GetActionElapsedSeconds() < std::max(0.0f, GetActionDurationSeconds() - phase->MoveCancelTailSeconds);
    }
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
    if (m_ChargeLevel && *m_ChargeLevel < settings->ChargeLevels.size())
    {
        return &settings->ChargeLevels[*m_ChargeLevel].Attack;
    }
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
