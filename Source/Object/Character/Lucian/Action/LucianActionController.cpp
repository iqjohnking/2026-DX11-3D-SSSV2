#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "Camera/CameraManager.h"
#include "Object/Character/Lucian/LucianCharacter.h"

// 状態の switch で扱いを決めていない値があればビルドを止める（default を書かない switch が対象）。
// Actionを増やしたときに、開始条件や更新の書き漏れを防ぐ。
#pragma warning(error: 4062)

// 処理の流れ（全体図は README「Lucian アクションコントローラー」節の「読み方ガイド」）：
//   HandleInput … 当フレームの入力を、現在の状態の接続規則（JSON）に当て、開始か先行入力の保存をする。
//   Update      … Actionの終了判定 → 移動 → 通常状態 → 時間を進めた後の終了判定 → 次のAnimationの予約。
// Actionごとの細かい処理（攻撃・ダッシュ・旋回・移動）は LucianAction_*.cpp に置く。

namespace
{
    using ActionState = LucianActionController::ActionState;
    using Animation = LucianAnimationState;
    using Mode = LucianCharacter::Mode;
    using Vector3 = DirectX::SimpleMath::Vector3;
    using Matrix = DirectX::SimpleMath::Matrix;

    // Actionが再生範囲を決めるPhase。入力待ちの待機・移動以外は、素材をActionの開始位置から再生する。
    bool IsPlayedFromPlaybackStart(const LucianActionPhaseSettings& phase)
    {
        return phase.End != LucianPhaseEnd::Input;
    }
}

// ===== 開始 =====

// 外部からの開始要求。現在の状態の規則に、このActionへ今すぐ移れる行があるときだけ始める。
// 始まれば Started、条件を満たさなければ Rejected を返す。
LucianActionController::StartResult LucianActionController::TryStart(ActionState actionState, const Vector3& direction)
{
    // 予約済みで未実装のAction。入口だけを明示し、状態は変更しない。
    if (actionState == ActionState::SelfDestruct)
    {
        if (CanHandleActionInput(direction))
        {
            return StartResult::NotImplemented;
        }
        return StartResult::Rejected;
    }
    for (const LucianTransitionRule& rule : GetCurrentTransitionRules())
    {
        if (rule.Target != actionState || !IsTransitionConditionMet(rule, direction))
        {
            continue;
        }
        const std::optional<float> secondsUntilOpen = GetSecondsUntilTransitionOpens(rule);
        const bool isWindowOpen = secondsUntilOpen.has_value() && secondsUntilOpen.value() <= 1.0e-6f;
        if (isWindowOpen && CanStartAction(actionState, direction))
        {
            if (BeginAction(actionState, direction))
            {
                return StartResult::Started;
            }
            return StartResult::Rejected;
        }
    }
    return StartResult::Rejected;
}

// 衝突通知後の成功イベント。スローもここから始める。
void LucianActionController::NotifyJustEvade(std::uint64_t attackerId)
{
    m_IsJustEvadeRequested = true;
    m_JustEvadeAttackerId = attackerId;
    CharacterBase* target = m_Character.FindJustEvadeTarget(attackerId, LucianCharacter::EvadeTarget::AttackerFirst);
    m_HeavyCounterTargetId = target ? target->GetId() : 0;
    // 成功した瞬間に決め、敵があとから入っても反撃を有効にしない。
    m_CanCounterFromJustEvade = target && m_Character.CanCounterJustEvadeTarget(*target, IsAirAction(m_ActionState));
    StartSlowMotion(m_Character.m_JustEvadeSettings.SlowSeconds, m_Character.m_JustEvadeSettings.SlowTimeScale);
    m_TriggeredEvents.push_back({m_ActionState, m_ActionPhase, "JustEvade"});
}

void LucianActionController::NotifyJustParry(std::uint64_t enemyId, bool isFirst)
{
    m_IsJustParryRequested = true;
    if (isFirst)
    {
        m_ParriedEnemyId = enemyId;
        m_IsParryShotRequested = true;
    }
    const LucianParrySlowMotionSettings& slow = m_Character.m_ActionSettings.JustParrySlowMotion;
    StartSlowMotion(isFirst ? slow.Seconds : std::max(slow.ChainSeconds, m_SlowMotionRemainingSeconds), slow.TimeScale);
}

void LucianActionController::StartSlowMotion(float seconds, float timeScale)
{
    m_SlowMotionSeconds = seconds;
    m_SlowMotionRemainingSeconds = seconds;
    m_SlowMotionTimeScale = timeScale;
}

// ===== 毎フレーム =====

// 入力をAction要求へ変換する。どの入力でどのActionへ移れるか、その優先順は接続規則の並び順だけで決まる。
// 最初に始まった（または先行入力として保存された）規則で、このフレームの入力の処理を終える。
void LucianActionController::HandleInput(const Input& input, float gameDeltaTime, float realDeltaTime)
{
    gameDeltaTime = (std::isfinite(gameDeltaTime) && gameDeltaTime > 0.0f) ? gameDeltaTime : 0.0f;
    realDeltaTime = (std::isfinite(realDeltaTime) && realDeltaTime > 0.0f) ? realDeltaTime : 0.0f;
    m_IsWalkRequested = input.IsWalkRequested;
    m_HasMoveInput = HasDirection(input.Direction);
    m_IsGroundJumpRequested = false;
    // ダッシュの Run 接続は終了時の入力で決めるため、ここでは消さない（方向なしで始まる後方ダッシュもつなぐ）。
    if (!m_Character.IsInputEnabled() || !m_HasMoveInput || m_IsWalkRequested)
    {
        m_HasRunIntent = false;
    }
    m_RunDirectionMemorySeconds = std::max(m_RunDirectionMemorySeconds - realDeltaTime, 0.0f);
    if (!CanHandleActionInput(input.Direction))
    {
        // 被弾・プレビュー中は先行入力も押し続けも引き継がない。操作が戻ってから数え直す。
        ClearBufferedAction();
        m_TransitionHoldRules = nullptr;
        CancelSuccessRequests();
        return;
    }
    if (m_BufferedAction.has_value())
    {
        m_BufferedAction->RemainingSeconds -= gameDeltaTime;
        if (m_BufferedAction->RemainingSeconds < 0.0f)
        {
            m_BufferedAction.reset();
        }
    }
    if (input.IsLightAttackPressed || input.IsHeavyAttackPressed)
    {
        m_Character.SetMode(Mode::Combat);
    }
    // 成功要求を先に消費し、同じ更新で押された反撃入力も新しい規則へ渡す。
    if (m_IsJustEvadeRequested)
    {
        const std::vector<LucianTransitionRule>& successRules = GetCurrentTransitionRules();
        for (std::size_t ruleIndex = 0; ruleIndex < successRules.size(); ++ruleIndex)
        {
            if (successRules[ruleIndex].Input == LucianTransitionInput::JustEvadeSucceeded &&
                TryTransition(successRules[ruleIndex], ruleIndex, input))
            {
                break;
            }
        }
        m_IsJustEvadeRequested = false;
        if (m_ActionState != ActionState::JustEvade)
        {
            StopSlowMotion();
        }
    }
    if (m_IsJustParryRequested)
    {
        const std::vector<LucianTransitionRule>& successRules = GetCurrentTransitionRules();
        for (std::size_t ruleIndex = 0; ruleIndex < successRules.size(); ++ruleIndex)
        {
            if (successRules[ruleIndex].Input == LucianTransitionInput::JustParrySucceeded &&
                TryTransition(successRules[ruleIndex], ruleIndex, input))
            {
                break;
            }
        }
        m_IsJustParryRequested = false;
        if (m_ActionState != ActionState::JustParry)
        {
            StopSlowMotion();
        }
    }
    UpdateParryTurns(realDeltaTime);
    // 派生の長押しは、スロー中も実際にボタンを押した長さで判定する。
    UpdateTransitionHoldSeconds(input, realDeltaTime);
    const std::vector<LucianTransitionRule>& transitionRules = GetCurrentTransitionRules();
    for (std::size_t ruleIndex = 0; ruleIndex < transitionRules.size(); ++ruleIndex)
    {
        if (TryTransition(transitionRules[ruleIndex], ruleIndex, input)) return;
    }
}

// 先行入力の消費とActionの終了 → 必要な事前サンプリング → 移動 → 通常状態 → 残りのサンプリング
// → 時間を進めた後の終了判定と、終了したActionから通常状態への切替 → 先行表示の予約。
void LucianActionController::Update(const Input& input, const StageCollisionData& stageCollision, float deltaTime)
{
    deltaTime = (std::isfinite(deltaTime) && deltaTime > 0.0f) ? deltaTime : 0.0f;
    m_DashCooldownRemainingSeconds = std::max(m_DashCooldownRemainingSeconds - deltaTime, 0.0f);
    m_DroneBeamCooldownRemainingSeconds = std::max(m_DroneBeamCooldownRemainingSeconds - deltaTime, 0.0f);
    LucianAnimationController& animationController = m_Character.m_AnimationController;
    UpdateHoldRelease(input);
    UpdateCurrentAction(input);
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!m_IsActionEventActive && phase && phase->Animation == animationController.GetAnimationState())
    {
        BeginActionEvents(true);
    }
    m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
    if (phase)
    {
        // スロー待機は実時間の残量から読み、ゲーム時間を重ねて加算しない。
        if (phase->End == LucianPhaseEnd::SlowMotion)
        {
            m_PhaseElapsedSeconds = GetCurrentPhaseElapsedSeconds();
        }
        else
        {
            m_PhaseElapsedSeconds += deltaTime;
        }
    }
    const bool isPreviouslyTurning = m_ActionState == ActionState::RunTurn180;
    const Matrix worldBeforeMovement = isPreviouslyTurning ? m_Character.GetWorldMatrix() : Matrix::Identity;
    // 跳躍・着地の自然終了も、通常状態へ渡す前に末尾のイベントを処理する。
    const bool isSampleBeforeMovement = IsExclusive(m_ActionState) || (phase && phase->End == LucianPhaseEnd::Animation);
    const float previousClipRatio = animationController.GetClipRatio();
    if (isSampleBeforeMovement)
    {
        animationController.Update(deltaTime);
    }
    // 地上攻撃の収刀以外では、再生位置の差から前進速度を求める。
    float attackMoveSpeed = 0.0f;
    const bool isGroundAttackOutsideRecovery = IsInNonRecoveryAttackPhase() && !IsAirAction(m_ActionState);
    if (isSampleBeforeMovement && phase && isGroundAttackOutsideRecovery && deltaTime > 0.0f)
    {
        const bool isDashAttack = m_ActionState == ActionState::AttackA && m_DashAttackDistance > 0.0f;
        const float currentDistance = isDashAttack ? GetDashAttackDistanceAt(animationController.GetClipRatio(), *phase) :
            GetAttackDistanceAt(animationController.GetClipRatio(), *phase);
        const float previousDistance = isDashAttack ? GetDashAttackDistanceAt(previousClipRatio, *phase) :
            GetAttackDistanceAt(previousClipRatio, *phase);
        attackMoveSpeed = (currentDistance - previousDistance) / deltaTime;
    }
    // Action時計で通過したイベントを処理してから移動する。接地・中断ではこの後に判定を閉じる。
    if (isSampleBeforeMovement)
    {
        DispatchActionEvents(m_PreviousPhaseSeconds);
    }
    const MovementInput movementInput = MakeMovementInput(input);
    const bool wasGrounded = m_Character.GetMovement().IsGrounded();
    ApplyMovement(deltaTime, stageCollision, movementInput, attackMoveSpeed);
    const CharacterMovementComponent& movementAfterUpdate = m_Character.GetMovement();
    if (movementAfterUpdate.HasJumpedThisFrame() || movementAfterUpdate.IsKnockbackActive())
    {
        m_JumpGraceRemainingSeconds = 0.0f;
    }
    else if (wasGrounded || movementAfterUpdate.IsGrounded())
    {
        m_JumpGraceRemainingSeconds = m_Character.m_ActionSettings.JumpStart.JumpGraceSeconds;
    }
    else
    {
        m_JumpGraceRemainingSeconds = std::max(m_JumpGraceRemainingSeconds - deltaTime, 0.0f);
    }
    m_IsGroundJumpRequested = false;
    const bool isPhaseStartedAfterMovement = UpdateLocomotionState(deltaTime, movementInput);
    if (isPreviouslyTurning)
    {
        RebaseRunTurnBlend(worldBeforeMovement);
    }
    if (!isSampleBeforeMovement)
    {
        animationController.Update(deltaTime);
        // 移動後に始まった跳躍・着地は、そのActionの時計を今回の更新分だけ進める。
        if (isPhaseStartedAfterMovement && GetCurrentPhaseSettings())
        {
            m_PreviousPhaseSeconds = m_PhaseElapsedSeconds;
            m_PhaseElapsedSeconds += deltaTime;
        }
        DispatchActionEvents(m_PreviousPhaseSeconds);
    }
    // 時間を進めたフレームで窓を確認する。最後の入力を自然終了より先に消費する。
    const bool isPreviouslyExclusive = IsExclusive(m_ActionState);
    UpdateCurrentAction(input);
    if (m_IsGroundJumpRequested)
    {
        CharacterMovementComponent& movement = m_Character.GetMovement();
        CharacterMovementComponent::MoveRequest request;
        request.HorizontalVelocity = movement.GetVelocity();
        request.IsJumpRequested = true;
        request.CanJumpAfterLedge = m_JumpGraceRemainingSeconds > 0.0f;
        movement.Update(m_Character, stageCollision, request, 0.0f);
        if (movement.HasJumpedThisFrame())
        {
            m_JumpGraceRemainingSeconds = 0.0f;
        }
        m_IsGroundJumpRequested = false;
        UpdateLocomotionState(0.0f, movementInput);
    }
    else if (isPreviouslyExclusive && !IsExclusive(m_ActionState))
    {
        // 自然終了したActionの次のAnimationを、同じ更新で正式に始める。翌フレームまで待つと先行表示が取り消される。
        // 時間と移動は進めない。Run 接続など終了処理で変わった意図は読み直す。
        // 先行表示と同じ目標なら、表示中の混合は BeginTransition がそのまま引き継ぐ。
        UpdateLocomotionState(0.0f, MakeMovementInput(input));
    }
    // 先行表示を始める前に、正式に選ばれた走行だけで運鏡を維持する。
    const bool isDashingForward = (m_ActionState == ActionState::DashForward) && !m_IsDashReversed;
    const bool isRunning = (m_ActionState == ActionState::Locomotion) && (animationController.GetAnimationState() == Animation::Run);
    // 小さな段差を降りる間は走行が続いているので、運鏡も切らない。
    const bool isInAir = !movementAfterUpdate.IsGrounded() && !movementAfterUpdate.IsInSmallDrop();
    if (!m_Character.IsInputEnabled() || isInAir || (!isDashingForward && !isRunning))
    {
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            cameras->ReleaseShots(CameraShotPlayer::ShotRelease::RunOnly);
        }
    }
    UpdateEarlyTransition(input);
}

// ===== 終了 =====

// 編集の適用・Animationプレビュー・勝利演出の前に、Actionと移動の意図をすべて捨てる。
// ノックバックと同じ中断に加えて、水平移動も止める。
void LucianActionController::CancelActionAndStopMovement()
{
    m_Character.GetMovement().StopHorizontalMovement();
    OnKnockback();
}

void LucianActionController::ClearBufferedAction()
{
    m_BufferedAction.reset();
}

// 成功のActionへ移る前なら、成功と一緒に始めたスローも止める。移った後のスローは EndCurrentAction が止める。
void LucianActionController::CancelSuccessRequests()
{
    if (m_IsJustEvadeRequested || m_IsJustParryRequested)
    {
        StopSlowMotion();
    }
    m_IsJustEvadeRequested = false;
    m_IsJustParryRequested = false;
    m_IsParryShotRequested = false;
    m_PendingParryDirections.clear();
    m_ParryTurnRemainingSeconds = 0.0f;
}

// 行動を中断する被弾（HitReaction の Stagger と Launch）による強制中断。Action・先行入力・先行表示をすべて捨てる。
// ノックバック中は CanHandleActionInput が入力を拒否するため、終わるまで新しいActionは始まらない。
void LucianActionController::OnKnockback()
{
    CancelSuccessRequests();
    m_Character.m_AnimationController.CancelEarlyTransition();
    FinishAction();
    m_IsDoubleJumpRequested = false;
    m_IsAirAttackHopRequested = false;
    m_JumpGraceRemainingSeconds = 0.0f;
    m_HasRunIntent = false;
    m_RunDirectionMemorySeconds = 0.0f;
    m_LocomotionSpeed = 0.0f;
}

// 死亡後は Dead に固定し、以後の要求をすべて拒否する。
void LucianActionController::OnDeath()
{
    EndCurrentAction(LiftedEnemies::Release);
    CancelSuccessRequests();
    m_CanCounterFromJustEvade = false;
    StopSlowMotion();
    EndActionEvents();
    m_Character.GetMovement().StopHorizontalMovement();
    m_Character.m_AttackColliders.Close();
    ++m_PhaseSerial;
    // 死亡遷移は先行表示も含めて、画面に出ている姿勢を混合元にする。
    m_DashStartCapsule.reset();
    m_ActionState = ActionState::Dead;
    m_HasRunIntent = false;
    m_IsDoubleJumpRequested = false;
    m_IsAirAttackHopRequested = false;
    m_LocomotionSpeed = 0.0f;
    ClearBufferedAction();
}

// ===== 細部 =====

// ----- 接続規則（HandleInput・先行入力・先行表示から） -----

// 実際の要求と操作提示の両方から呼ぶ。状態を変更しない。
// 生存・入力有効・ノックバック中でない・プレビュー外で、方向が有限値のときだけ操作を受け付ける。
bool LucianActionController::CanHandleActionInput(const Vector3& direction) const
{
    if (!m_Character.IsAlive() || !m_Character.IsInputEnabled()) return false;

    if (m_Character.GetMovement().IsKnockbackActive()) return false;

    if (m_Character.m_AnimationController.IsPreviewing()) return false;

    return std::isfinite(direction.x) && std::isfinite(direction.y) && std::isfinite(direction.z);
}

// 現在の状態で試す規則。自身で終わりを決めるActionはそのActionの規則、それ以外は通常状態の規則。
const std::vector<LucianTransitionRule>& LucianActionController::GetCurrentTransitionRules() const
{
    static const std::vector<LucianTransitionRule> kNoTransitions;
    if (!IsExclusive(m_ActionState)) return m_Character.m_ActionSettings.FreeTransitions;

    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (settings)
    {
        return settings->Transitions;
    }
    return kNoTransitions;
}

// 規則の入力と条件が成り立つとき、範囲が開いていれば移り、まだなら先行入力として保存する。どちらかをしたら true。
bool LucianActionController::TryTransition(const LucianTransitionRule& rule, std::size_t ruleIndex, const Input& input)
{
    if (!IsTransitionInputActive(rule, input) || !IsTransitionConditionMet(rule, input.Direction)) return false;

    // 押下秒数は HandleInput で数えた一覧のもの。同じ更新で別のActionへ移った後は、まだ数えていないため成立しない。
    if (!IsTransitionHoldSatisfied(rule, ruleIndex)) return false;

    const std::optional<float> secondsUntilOpen = GetSecondsUntilTransitionOpens(rule);
    if (!secondsUntilOpen.has_value()) return false;

    const float waitSeconds = secondsUntilOpen.value();
    if (waitSeconds <= 1.0e-6f && CanStartAction(rule.Target, input.Direction))
    {
        return BeginAction(rule.Target, input.Direction);
    }
    // 範囲が開くまでの時間が保存秒数以内なら覚えておき、開いた最初の更新で始める。前の先行入力は置き換える。
    if (rule.BufferSeconds <= 0.0f) return false;

    if (waitSeconds > rule.BufferSeconds + 1.0e-6f) return false;

    if (!m_Character.m_AnimationController.HasAnimationClip(GetFirstPhaseAnimation(rule.Target))) return false;

    m_BufferedAction = BufferedAction{rule, input.Direction, rule.BufferSeconds};
    return true;
}

bool LucianActionController::IsTransitionInputActive(const LucianTransitionRule& rule, const Input& input) const
{
    switch (rule.Input)
    {
    case LucianTransitionInput::LightAttackPressed: return input.IsLightAttackPressed;
    case LucianTransitionInput::LightAttackHeld: return input.IsLightAttackHeld;
    case LucianTransitionInput::HeavyAttackPressed: return input.IsHeavyAttackPressed;
    case LucianTransitionInput::HeavyAttackHeld: return input.IsHeavyAttackHeld;
    case LucianTransitionInput::JumpPressed: return input.IsJumpPressed;
    case LucianTransitionInput::JumpHeld: return input.IsJumpHeld;
    case LucianTransitionInput::DashPressed: return input.IsDashPressed;
    case LucianTransitionInput::PodProgramPressed: return input.IsPodProgramPressed;
    case LucianTransitionInput::GuardHeld: return input.IsGuardHeld;
    case LucianTransitionInput::JustEvadeSucceeded: return m_IsJustEvadeRequested;
    case LucianTransitionInput::JustParrySucceeded: return m_IsJustParryRequested;
    case LucianTransitionInput::Move: return HasDirection(input.Direction) && !input.IsWalkRequested;
    }
    return false;
}

// 接地と方向の条件。未指定の条件は問わない。
bool LucianActionController::IsTransitionConditionMet(const LucianTransitionRule& rule, const Vector3& direction) const
{
    if (rule.IsGrounded.has_value())
    {
        const bool isGroundedInRule = rule.IsGrounded.value();
        const bool isCharacterGrounded = m_Character.GetMovement().IsGrounded();
        if (isGroundedInRule != isCharacterGrounded) return false;
    }

    if (rule.HasDirection.has_value())
    {
        const bool hasDirectionInRule = rule.HasDirection.value();
        const bool hasInputDirection = HasDirection(direction);
        if (hasDirectionInRule != hasInputDirection) return false;
    }

    return true;
}

// 正式な接続と先行表示は同じ押下秒数を確認する。
bool LucianActionController::IsTransitionHoldSatisfied(const LucianTransitionRule& rule, std::size_t ruleIndex) const
{
    if (rule.HoldSeconds <= 0.0f) return true;

    // 押下秒数は、数えたときと同じ規則の一覧にいる間だけ有効。
    if (m_TransitionHoldRules != &GetCurrentTransitionRules()) return false;

    if (ruleIndex >= m_TransitionHoldSeconds.size()) return false;

    return m_TransitionHoldSeconds[ruleIndex] + 1.0e-6f >= rule.HoldSeconds;
}

// 規則の範囲が開くまでのゲーム時間。0 は今すぐ、nullopt は範囲を過ぎたか届かないことを表す。
// 通常状態の規則はActionの時計を持たないため常に今すぐ。
std::optional<float> LucianActionController::GetSecondsUntilTransitionOpens(const LucianTransitionRule& rule) const
{
    const bool isCounter = rule.Target == ActionState::JustEvadeAttack || rule.Target == ActionState::AirJustEvadeAttack;
    if (isCounter && !m_CanCounterFromJustEvade) return std::nullopt;

    // 使い終えた段は先行入力にも残さず、次の規則へ回す。
    if (rule.Target == ActionState::AirAttack && m_HasUsedAirAttack) return std::nullopt;

    if (rule.Target == ActionState::AirAttackB && (!m_HasUsedAirAttack || m_HasUsedAirAttackB)) return std::nullopt;

    if (rule.Target == ActionState::AirAttackC && (!m_HasUsedAirAttackB || m_HasUsedAirAttackC)) return std::nullopt;

    const std::optional<float> windowSeconds = IsExclusive(m_ActionState) ? GetSecondsUntilWindowOpens(rule.Window) : 0.0f;
    if (windowSeconds.has_value() && IsDroneBeam(rule.Target))
    {
        return std::max(windowSeconds.value(), m_DroneBeamCooldownRemainingSeconds);
    }
    if (!windowSeconds.has_value() || !IsGroundDash(rule.Target)) return windowSeconds;

    // 地上ダッシュの冷却はダッシュが終わってから数えるため、地上ダッシュ中は窓が開いた後にさらに冷却秒数を待つ。
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (IsGroundDash(m_ActionState) && settings)
    {
        return windowSeconds.value() + settings->CooldownSeconds;
    }
    return std::max(windowSeconds.value(), m_DashCooldownRemainingSeconds);
}

std::optional<float> LucianActionController::GetSecondsUntilWindowOpens(const LucianActionWindowSettings& window) const
{
    // 範囲の基準になる区間（Action全体または指定のPhase）の長さと、その区間の経過秒数。
    // 指定のPhaseにまだ着いていないときは、着くまでの秒数を負の経過秒数として持つ。
    float windowElapsedSeconds = 0.0f;
    float windowDurationSeconds = 0.0f;
    if (!window.Phase.has_value())
    {
        const std::optional<float> totalActionSeconds = GetTotalActionSeconds();
        const std::optional<float> actionRatio = GetActionRatio();
        if (!totalActionSeconds.has_value() || !actionRatio.has_value()) return std::nullopt;

        windowDurationSeconds = totalActionSeconds.value();
        windowElapsedSeconds = actionRatio.value() * windowDurationSeconds;
    }
    else
    {
        const LucianActionSettings* settings = GetCurrentActionSettings();
        if (!settings) return std::nullopt;

        const LucianPhase windowPhase = window.Phase.value();
        bool hasReachedCurrentPhase = false;
        bool hasFoundWindowPhase = false;
        float secondsUntilWindowPhase = 0.0f;
        for (const LucianActionPhaseSettings& phase : settings->Phases)
        {
            const bool isCurrentPhase = (phase.Phase == m_ActionPhase);
            if (isCurrentPhase)
            {
                hasReachedCurrentPhase = true;
            }
            if (!hasReachedCurrentPhase)
            {
                continue;
            }
            const bool isTimed = phase.IsTimed();
            const float phaseElapsedSeconds = isCurrentPhase ? GetCurrentPhaseElapsedSeconds() : 0.0f;
            if (phase.Phase == windowPhase)
            {
                // 不定長のPhaseは全期間の許可だけ。到着前の接地時刻などは予測しない。
                if (!isTimed) return secondsUntilWindowPhase;

                windowDurationSeconds = GetPhaseDurationSeconds(phase);
                windowElapsedSeconds = isCurrentPhase ? std::min(phaseElapsedSeconds, windowDurationSeconds) : -secondsUntilWindowPhase;
                hasFoundWindowPhase = true;
                break;
            }
            if (!isTimed) return std::nullopt;

            const float phaseRemainingSeconds = GetPhaseDurationSeconds(phase) - phaseElapsedSeconds;
            secondsUntilWindowPhase += std::max(0.0f, phaseRemainingSeconds);
        }
        if (!hasFoundWindowPhase) return std::nullopt;
    }
    const float windowStartSeconds = window.StartRatio * windowDurationSeconds;
    const float windowEndSeconds = window.EndRatio * windowDurationSeconds;
    if (window.IsEndExclusive && windowElapsedSeconds >= windowEndSeconds) return std::nullopt;

    if (windowElapsedSeconds > windowEndSeconds + 1.0e-6f) return std::nullopt;

    return std::max(0.0f, windowStartSeconds - windowElapsedSeconds);
}

// 移り先のActionが自身で持つ開始条件。いつ・どの入力で・どんな条件で移れるかは接続規則が決める。
// 新規入力・先行入力・操作提示で同じ条件を使う。
bool LucianActionController::CanStartAction(ActionState targetState, const Vector3& direction) const
{
    if (!CanHandleActionInput(direction)) return false;

    // 移り先にできない状態（通常状態・未実装）は、総表の IsTransitionTarget で一括して断る。
    if (!LucianActionTable::GetActionStateEntry(targetState).IsTransitionTarget) return false;

    const bool isGrounded = m_Character.GetMovement().IsGrounded();
    switch (targetState)
    {
    // 離地直後は地上跳躍を優先し、跳躍後は二段ジャンプを使える。
    case ActionState::JustEvade: return m_IsJustEvadeRequested;
    case ActionState::JustEvadeAttack:
    case ActionState::AirJustEvadeAttack:
        if (!m_CanCounterFromJustEvade) return false;
        if ((targetState == ActionState::AirJustEvadeAttack) != m_WasJustEvadeAirborne) return false;
        if (m_WasJustEvadeAirborne && m_Character.m_ActionSettings.AirJustEvadeAttack.Phases.empty()) return false;
        if (m_ActionState != ActionState::JustEvade || m_HeavyCounterTargetId == 0) return false;
        return m_Character.FindJustEvadeTarget(m_HeavyCounterTargetId, LucianCharacter::EvadeTarget::Exact) != nullptr;
    case ActionState::JustEvadeWarp:
        if (m_ActionState != ActionState::JustEvade) return false;
        return m_Character.FindJustEvadeTarget(m_JustEvadeAttackerId, LucianCharacter::EvadeTarget::LockFirst) != nullptr;
    case ActionState::JustParry: return m_IsJustParryRequested;
    case ActionState::ParryCounter:
        if (m_ActionState != ActionState::JustParry) return false;
        return m_Character.FindJustEvadeTarget(m_ParriedEnemyId, LucianCharacter::EvadeTarget::Exact) != nullptr;
    case ActionState::Run: return isGrounded && HasDirection(direction);
    case ActionState::JumpStart: return isGrounded || m_JumpGraceRemainingSeconds > 0.0f;
    // ノックバック中は CanHandleActionInput が拒否するため、空中ジャンプの回数も消費しない。
    case ActionState::DoubleJump: return !isGrounded && m_JumpGraceRemainingSeconds <= 0.0f && !m_HasUsedDoubleJump;
    case ActionState::AirDashForward:
    case ActionState::AirDashBackward: return !isGrounded && !m_HasUsedAirDash;
    // 走行中に移動方向を大きく反転したときだけ。先行入力が残っている間は始めない。
    case ActionState::RunTurn180: return !m_BufferedAction.has_value() && CanStartRunTurn(direction);
    case ActionState::DroneBeam: return isGrounded && m_DroneBeamCooldownRemainingSeconds <= 0.0f;
    case ActionState::AirDroneBeam: return !isGrounded && m_DroneBeamCooldownRemainingSeconds <= 0.0f;
    // 規則の条件だけで始められるAction。
    case ActionState::DashForward:
    case ActionState::DashBackward:
    case ActionState::AttackA:
    case ActionState::AttackB:
    case ActionState::AttackC:
    case ActionState::HeavyAttack:
    case ActionState::AirHeavyAttack:
    case ActionState::AirAttack:
    case ActionState::AirAttackB:
    case ActionState::AirAttackC:
    case ActionState::SpinAttack:
    case ActionState::LaunchAttack:
    case ActionState::LaunchRiseAttack:
    case ActionState::SlamAttack:
    case ActionState::Guard:
    case ActionState::DroneHold: return true;
    // 総表で移り先にしていない状態。上の確認でここには来ない。SelfDestruct は未実装。
    case ActionState::Locomotion:
    case ActionState::CombatIdle:
    case ActionState::Airborne:
    case ActionState::Landing:
    case ActionState::SelfDestruct:
    case ActionState::Dead:
    case ActionState::Count: return false;
    }
    return false;
}

// 押し続けの規則ごとに、規則の入力と条件が成り立っている間だけ押下秒数を数える。外れたら 0 へ戻す。
// 規則の一覧が変わった（別のActionに移った）ときも数え直すため、Actionを終えた後は押し直さなくても改めて数える。
void LucianActionController::UpdateTransitionHoldSeconds(const Input& input, float deltaTime)
{
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitionRules();
    if (m_TransitionHoldRules != &rules || m_TransitionHoldSeconds.size() != rules.size())
    {
        m_TransitionHoldRules = &rules;
        m_TransitionHoldSeconds.assign(rules.size(), 0.0f);
    }
    for (std::size_t ruleIndex = 0; ruleIndex < rules.size(); ++ruleIndex)
    {
        const LucianTransitionRule& rule = rules[ruleIndex];
        if (rule.HoldSeconds <= 0.0f)
        {
            continue;
        }
        const bool isActive = IsTransitionInputActive(rule, input) && IsTransitionConditionMet(rule, input.Direction);
        m_TransitionHoldSeconds[ruleIndex] = isActive ? m_TransitionHoldSeconds[ruleIndex] + deltaTime : 0.0f;
    }
}

// ----- Actionの開始（BeginAction と各Actionの Begin… から） -----

// 開始条件を確認済みのActionを、各Actionの開始処理へ渡す。方向の水平化だけを共用する。
bool LucianActionController::BeginAction(ActionState actionState, const Vector3& direction)
{
    Vector3 horizontal = direction;
    // ロック中、近くの敵への攻撃はスティックではなく敵の方向を使う。転向の仕組みは同じで、方向の出どころだけが変わる。
    // 2D の区域は攻撃の向きを移動軸に保つため、3D の自由移動だけで行う。
    const bool isAssistedAttack = (actionState == ActionState::AttackA || actionState == ActionState::AttackB ||
        actionState == ActionState::AttackC || actionState == ActionState::LaunchAttack || actionState == ActionState::SlamAttack ||
        IsHeavyAttack(actionState) || IsAirLightAttack(actionState)) &&
        m_Character.GetMovement().GetAreaMovementSettings().Mode == AreaMovementMode::Free3D;
    if (isAssistedAttack)
    {
        if (const std::optional<Vector3> target = m_Character.GetLockOnTargetPosition())
        {
            Vector3 toTarget = *target - m_Character.GetWorldPosition();
            toTarget.y = 0.0f;
            const float assistDistance = m_Character.m_LockOn.GetSettings().AttackAssistDistance;
            if (toTarget.LengthSquared() <= assistDistance * assistDistance)
            {
                horizontal = toTarget;
            }
        }
    }
    horizontal.y = 0.0f;
    if (HasDirection(horizontal))
    {
        horizontal.Normalize();
    }
    switch (actionState)
    {
    case ActionState::Locomotion: return BeginLocomotionAction(actionState);
    case ActionState::CombatIdle: return BeginCombatIdle();
    case ActionState::RunTurn180: return BeginRunTurn();
    case ActionState::DashForward: return BeginDashForward(horizontal);
    case ActionState::DashBackward: return BeginDashBackward(horizontal);
    case ActionState::AirDashForward: return BeginAirDashForward(horizontal);
    case ActionState::AirDashBackward: return BeginAirDashBackward(horizontal);
    case ActionState::JustEvade: return BeginJustEvade();
    case ActionState::JustEvadeAttack: return BeginJustEvadeAttack();
    case ActionState::AirJustEvadeAttack: return BeginAirJustEvadeAttack();
    case ActionState::JustEvadeWarp: return BeginJustEvadeWarp();
    case ActionState::Run: return BeginRun();
    case ActionState::AttackA: return BeginAttackA(horizontal);
    case ActionState::AttackB: return BeginAttackB(horizontal);
    case ActionState::AttackC: return BeginAttackC(horizontal);
    case ActionState::HeavyAttack: return BeginHeavyAttack(horizontal);
    case ActionState::AirHeavyAttack: return BeginAirHeavyAttack(horizontal);
    case ActionState::AirAttack:
    case ActionState::AirAttackB:
    case ActionState::AirAttackC: return BeginAirAttack(actionState, horizontal);
    case ActionState::SpinAttack: return BeginSpinAttack(horizontal);
    case ActionState::JumpStart: return BeginJumpStart();
    case ActionState::Airborne: return BeginLocomotionAction(actionState);
    case ActionState::Landing: return BeginLocomotionAction(actionState);
    case ActionState::DoubleJump: return BeginDoubleJump();
    case ActionState::LaunchAttack: return BeginLaunchAttack(horizontal);
    case ActionState::LaunchRiseAttack: return BeginLaunchRiseAttack();
    case ActionState::SlamAttack: return BeginSlamAttack(horizontal);
    case ActionState::Guard: return BeginGuard();
    case ActionState::JustParry: return BeginJustParry();
    case ActionState::ParryCounter: return BeginParryCounter();
    case ActionState::DroneHold: return BeginDroneHold();
    case ActionState::DroneBeam:
    case ActionState::AirDroneBeam: return BeginDroneBeam(actionState, horizontal);
    case ActionState::SelfDestruct: return false;
    case ActionState::Dead: return false;
    case ActionState::Count: return false;
    }
    return false;
}

// 開始の時機はAction側が決め、遷移は混合方法だけを与える。
bool LucianActionController::BeginActionAnimation(ActionState actionState, bool canRestartAnimation)
{
    const Animation targetAnimation = GetFirstPhaseAnimation(actionState);
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(actionState);
    if (!settings || settings->Phases.empty()) return false;

    const LucianActionPhaseSettings& phase = settings->Phases.front();
    LucianAnimationController& animationController = m_Character.m_AnimationController;
    m_Character.m_Playbacks[static_cast<std::size_t>(targetAnimation)] = phase.Playback;
    animationController.ApplyPlaybackToAnimators();
    // 同じAnimationを再生中なら、混合せずに先頭から再生し直す。
    const bool isSameAnimationPlaying = (animationController.GetAnimationState() == targetAnimation);
    if (canRestartAnimation && isSameAnimationPlaying)
    {
        return animationController.PlayAnimationImmediately(targetAnimation);
    }
    return animationController.TransitionTo(targetAnimation, MakeAnimationTransition(targetAnimation, &phase));
}

// 正式な遷移の設定。Action時計を持つPhaseへ移るときは、開始位置をActionの再生範囲で決める。
// 遷移の Target Start は待機・移動など、Action時計を持たない表示にだけ使う。
AnimationTransitionSettings LucianActionController::MakeAnimationTransition(Animation targetAnimation, const LucianActionPhaseSettings* phase) const
{
    const LucianAnimationController& animationController = m_Character.m_AnimationController;
    AnimationTransitionSettings transition = animationController.GetTransitionSettings(animationController.GetAnimationState(), targetAnimation);
    if (phase && IsPlayedFromPlaybackStart(*phase))
    {
        transition.TargetStartClipRatio = phase->Playback.StartClipRatio;
    }
    return transition;
}

// 表示の開始が成功してから、前の判定を閉じて正式なActionを切り替える。
void LucianActionController::InitializeActionState(ActionState actionState)
{
    // 反撃から空中攻撃へつなぐ。自分の浮遊は止めるが、敵は浮かせたままにして連携できるようにする。
    // 同じ反撃をやり直すときは、浮遊と分身を止めない。
    if (m_ActionState != ActionState::JustEvadeAttack || actionState != ActionState::JustEvadeAttack)
    {
        EndCurrentAction(LiftedEnemies::Keep);
    }
    m_Character.m_AttackColliders.Close();
    StartDashCooldown();
    ++m_ActionInstanceId;
    m_ChargeLevelIndex.reset();
    m_HoldReleaseSeconds.reset();
    m_DashStartCapsule.reset();
    if (actionState != ActionState::JustEvade)
    {
        m_CanCounterFromJustEvade = false;
    }
    // 密着時は移動を省く。開始時の音イベントより先に反撃を区別する。
    const bool isFromEvade = m_ActionState == ActionState::JustEvade || m_ActionState == ActionState::JustEvadeWarp;
    m_IsWarpSlashActive = isFromEvade && (actionState == ActionState::AttackA || actionState == ActionState::AirAttack);
    m_ActionState = actionState;
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(actionState);
    if (settings && !settings->Phases.empty())
    {
        m_ActionPhase = settings->Phases.front().Phase;
    }
    m_PreviousMoveDirection = Vector3::Zero;
}

// 地上ダッシュを離れるときに冷却を始める。
void LucianActionController::StartDashCooldown()
{
    if (!IsGroundDash(m_ActionState)) return;

    const LucianActionSettings* settings = GetCurrentActionSettings();
    m_DashCooldownRemainingSeconds = settings ? settings->CooldownSeconds : 0.0f;
}

// Actionの開始時に、前のActionから残った時計・先行入力・走行方向の記憶・攻撃の旋回を消し、開始時の向きを記録する。
// 素材はActionの再生範囲の先頭から始まるため、Action時計も常に 0 秒から始める。
void LucianActionController::ResetForActionStart()
{
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    m_BufferedAction.reset();
    m_RunDirectionMemorySeconds = 0.0f;
    m_AttackTurnProgress = 1.0f;
    m_ActionStartYaw = m_Character.GetWorldRotation().y;
}

// ----- 毎フレームの進行（Update から） -----

// Hold Phaseで初めてボタンを放した時刻を記録する。放した後は押し直しても溜めを再開しない。
void LucianActionController::UpdateHoldRelease(const Input& input)
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase || phase->End != LucianPhaseEnd::Hold) return;

    if (m_HoldReleaseSeconds.has_value() || IsHoldInputHeld(input)) return;

    m_HoldReleaseSeconds = m_PhaseElapsedSeconds;
}

// 排他的なActionの終了判定。最後に保存した先行入力を、自然終了より先に確認する。
void LucianActionController::UpdateCurrentAction(const Input& input)
{
    if (TryConsumeBufferedAction()) return;

    if (!IsExclusive(m_ActionState)) return;

    // 空中へ出た地上Action、または現在のPhaseとは別の表示へ切り替わったActionは終える。
    // 空中ActionのPhaseは接地で進むため、空中にいることでは終えない。
    const bool isGroundActionInAir = !IsAirAction(m_ActionState) && !m_Character.GetMovement().IsGrounded();
    if (isGroundActionInAir || m_Character.m_AnimationController.GetAnimationState() != GetCurrentPhaseAnimation())
    {
        FinishAction();
        return;
    }
    // 押し続けの規則（揮刀の終わりの回転派生など）は、Phaseを進める前にここでActionの時計に当てる。
    // 押した瞬間の規則は HandleInput で一度だけ試し、ここでは繰り返さない。
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitionRules();
    for (std::size_t ruleIndex = 0; ruleIndex < rules.size(); ++ruleIndex)
    {
        const LucianTransitionRule& rule = rules[ruleIndex];
        if (!IsHeldTransitionInput(rule.Input))
        {
            continue;
        }
        if (TryTransition(rule, ruleIndex, input)) return;
    }
    // 空中重攻撃は Update を持たない。Phase は接地で進むため、移動の後の CheckGround が進める。
    if (const auto update = GetActionHooks(m_ActionState).Update)
    {
        (this->*update)(input);
    }
}

// 保存した入力を、規則の範囲が開いた時点で開始する。開始すれば true。
bool LucianActionController::TryConsumeBufferedAction()
{
    if (!m_BufferedAction.has_value()) return false;

    const BufferedAction request = m_BufferedAction.value();
    if (request.RemainingSeconds < 0.0f) return false;

    if (!IsTransitionConditionMet(request.Rule, request.Direction)) return false;

    const std::optional<float> secondsUntilOpen = GetSecondsUntilTransitionOpens(request.Rule);
    if (!secondsUntilOpen.has_value() || secondsUntilOpen.value() > 1.0e-6f) return false;

    if (!CanStartAction(request.Rule.Target, request.Direction)) return false;

    return BeginAction(request.Rule.Target, request.Direction);
}

// 状態ごとの毎フレームの処理の表。LucianActionState と同じ順で、全ての値を一行ずつ。排他でない状態は持たない。
// Actionを増やすときは、ここに一行と、そのActionの LucianAction_*.cpp に処理を加える。
const LucianActionController::ActionHooks& LucianActionController::GetActionHooks(ActionState actionState)
{
    using C = LucianActionController;
    static constexpr ActionHooks kHooks[] =
    {
        // 状態                           Update                    Move                       CheckGround                         SelectEarlyTransition
        {ActionState::Locomotion},
        {ActionState::CombatIdle},
        {ActionState::RunTurn180,      &C::UpdateRunTurn,         &C::MoveRunTurn,           &C::CheckGroundForGroundAction},
        {ActionState::DashForward,     &C::UpdateDash,            &C::MoveDash,              &C::CheckGroundForGroundAction,    &C::SelectDashEarlyTransition},
        {ActionState::DashBackward,    &C::UpdateDash,            &C::MoveDash,              &C::CheckGroundForGroundAction,    &C::SelectDashEarlyTransition},
        {ActionState::AttackA,         &C::UpdateAttackA,         &C::MoveSwordAttack,       &C::CheckGroundForGroundAction,    &C::SelectAttackARecoveryEarlyTransition},
        {ActionState::AttackB,         &C::UpdateAttackB,         &C::MoveSwordAttack,       &C::CheckGroundForGroundAction,    &C::SelectAttackBRecoveryEarlyTransition},
        {ActionState::AttackC,         &C::UpdateAttackC,         &C::MoveSwordAttack,       &C::CheckGroundForGroundAction},
        {ActionState::HeavyAttack,     &C::UpdateHeavyAttack,     &C::MoveHeavyAttack,       &C::CheckGroundForGroundAction},
        {ActionState::AirHeavyAttack,  nullptr,                   &C::MoveAirHeavyAttack,    &C::CheckGroundAirHeavyAttack,     &C::SelectAirHeavyAttackExitEarlyTransition},
        {ActionState::AirAttack,       &C::UpdateAirAttack,       &C::MoveAirAttack,         &C::CheckGroundAirAttack},
        {ActionState::AirAttackB,      &C::UpdateAirAttack,       &C::MoveAirAttack,         &C::CheckGroundAirAttack},
        {ActionState::AirAttackC,      &C::UpdateAirAttack,       &C::MoveAirAttack,         &C::CheckGroundAirAttack},
        {ActionState::SpinAttack,      &C::UpdateSpinAttack,      &C::MoveSpinAttack,        &C::CheckGroundForGroundAction},
        {ActionState::JumpStart},
        {ActionState::Airborne},
        {ActionState::Landing},
        {ActionState::DoubleJump},
        {ActionState::DroneHold,         &C::UpdateDroneHold,         &C::MoveDroneHold,           &C::CheckGroundDroneHold},
        {ActionState::SelfDestruct},
        {ActionState::Dead},
        {ActionState::JustEvade,       &C::UpdateJustEvade,       &C::MoveJustEvade,         &C::CheckGroundJustEvade,    &C::SelectJustEvadeEarlyTransition},
        {ActionState::JustEvadeAttack, &C::UpdateJustEvadeAttack, &C::MoveJustEvadeAttack,   &C::CheckGroundJustEvadeAttack,    &C::SelectJustEvadeAttackEarlyTransition},
        {ActionState::Run},
        {ActionState::AirDashForward,  &C::UpdateAirDashForward,  &C::MoveAirDash,           &C::CheckGroundAirDash},
        {ActionState::AirDashBackward, &C::UpdateAirDashBackward, &C::MoveAirDash,           &C::CheckGroundAirDash},
        {ActionState::AirJustEvadeAttack, &C::UpdateAirJustEvadeAttack, &C::MoveAirJustEvadeAttack, &C::CheckGroundJustEvadeAttack, &C::SelectJustEvadeAttackEarlyTransition},
        {ActionState::JustEvadeWarp, &C::UpdateJustEvadeWarp, &C::MoveJustEvadeWarp, &C::CheckGroundJustEvadeAttack, &C::SelectJustEvadeAttackEarlyTransition},
        {ActionState::DroneBeam,       &C::UpdateDroneBeam,       &C::MoveDroneBeam,         &C::CheckGroundForGroundAction},
        {ActionState::AirDroneBeam,    &C::UpdateDroneBeam,       &C::MoveAirDroneBeam,      &C::CheckGroundAirDroneBeam},
        {ActionState::LaunchAttack,    &C::UpdateLaunchAttack,    &C::MoveSwordAttack,       &C::CheckGroundForGroundAction},
        {ActionState::LaunchRiseAttack, &C::UpdateLaunchRiseAttack, &C::MoveLaunchRiseAttack, &C::CheckGroundJustEvadeAttack, &C::SelectJustEvadeAttackEarlyTransition},
        {ActionState::SlamAttack,      &C::UpdateSlamAttack,      &C::MoveSwordAttack,       &C::CheckGroundForGroundAction},
        {ActionState::Guard,           &C::UpdateGuard,           &C::MoveGuard,             &C::CheckGroundForGroundAction,    &C::SelectGuardEarlyTransition},
        {ActionState::JustParry,       &C::UpdateJustParry,       &C::MoveJustParry,         &C::CheckGroundForGroundAction,    &C::SelectGuardEarlyTransition},
        {ActionState::ParryCounter,    &C::UpdateParryCounter,    &C::MoveParryCounter,      &C::CheckGroundForGroundAction},
    };
    static_assert(std::size(kHooks) == static_cast<std::size_t>(ActionState::Count), "kHooks must have one row for every LucianActionState.");
    static_assert(LucianActionTable::IsOrderedByEnum(kHooks, &ActionHooks::State), "kHooks must follow the LucianActionState order.");
    return kHooks[static_cast<std::size_t>(actionState)];
}

// 地上Actionは空中へ出たら終え、この更新のうちに通常状態（空中待機）へ移る。
bool LucianActionController::CheckGroundForGroundAction(const MovementInput&)
{
    if (m_Character.GetMovement().IsGrounded()) return true;

    FinishAction();
    return false;
}

// 通常移動の意図。終了処理の後も同じ規則で作り直せるように一か所で組み立てる。
LucianActionController::MovementInput LucianActionController::MakeMovementInput(const Input& input) const
{
    const Vector3 direction = m_Character.GetLocomotionMoveDirection(input.Direction);
    const bool hasMoveInput = HasDirection(direction);

    bool isRunRequested = false;
    const bool isWalkRequested = input.IsWalkRequested && !m_HasRunIntent;
    if (m_Character.IsInputEnabled() && !isWalkRequested)
    {
        isRunRequested = m_HasRunIntent;
    }

    return MovementInput{direction, hasMoveInput, isWalkRequested, isRunRequested, m_IsGroundJumpRequested};
}

// 先行入力を優先し、それがなければ各Actionに次のAnimationを尋ねる。正式なAction時計は進めない。
//
// 注意：先行表示の「どのAnimationへ混ぜるか」はここ（と各Actionの Select…EarlyTransition）が毎フレーム推測する。
// F3 の遷移エディターで設定できるのは「その組み合わせをどう混ぜるか」（startMode・blendSeconds など）だけで、
// 組み合わせを予告するかどうかは設定では決まらない。予告しない組み合わせ（処理の表で SelectEarlyTransition を持たない Action、
// 空中のAction、JustEvade など）は、startMode を BeforeEnd にしても何も起きない。
// つまり設定が効くかどうかは、実際にどの Action の終了先がこのコードで決め打ち・予告されているかによる。
// 決め打ちの例：AirHeavyAttack → CombatIdle、JumpStart → AirIdle、CombatIdle → Idle、AttackA/B → 収刀 Phase。
// 予告の目標は正式な終了処理の選択と一致させること（食い違うと、画面は A へ混ぜたのに実際は B へ移る）。
// 新しい Action の先行表示を足すときは、そのActionに Select…EarlyTransition を作り、処理の表（GetActionHooks）へ書く。
void LucianActionController::UpdateEarlyTransition(const Input& input)
{
    LucianAnimationController& animationController = m_Character.m_AnimationController;
    EarlyTransitionTarget earlyTransitionTarget;
    if (IsExclusive(m_ActionState) && m_Character.GetMovement().IsGrounded())
    {
        // 跳躍は物理更新で始めるため予告しない。それ以外の先行入力は自然終了より優先する。
        const bool hasBufferedNonJump = m_BufferedAction.has_value() && m_BufferedAction->Rule.Target != ActionState::JumpStart;
        if (hasBufferedNonJump)
        {
            const ActionState bufferedTargetAction = m_BufferedAction->Rule.Target;
            earlyTransitionTarget.Animation = GetFirstPhaseAnimation(bufferedTargetAction);
            const LucianActionSettings* targetActionSettings = m_Character.m_ActionSettings.Find(bufferedTargetAction);
            if (targetActionSettings && !targetActionSettings->Phases.empty())
            {
                earlyTransitionTarget.PhaseSettings = &targetActionSettings->Phases.front();
            }
        }
        else
        {
            earlyTransitionTarget.Animation = GetGroundAnimation(input);
            if (const auto select = GetActionHooks(m_ActionState).SelectEarlyTransition)
            {
                (this->*select)(input, earlyTransitionTarget);
            }
            if (m_ActionState != ActionState::JustEvade)
            {
                SelectHeldRuleEarlyTransition(input, earlyTransitionTarget);
            }
            // 選んだ Phase の再生設定を、先行表示の Animator が使えるよう先に置く（先行入力の目標は従来どおり置かない）。
            const bool isOtherAnimation = earlyTransitionTarget.Animation && *earlyTransitionTarget.Animation != animationController.GetAnimationState();
            if (earlyTransitionTarget.PhaseSettings && isOtherAnimation)
            {
                m_Character.m_Playbacks[static_cast<std::size_t>(*earlyTransitionTarget.Animation)] = earlyTransitionTarget.PhaseSettings->Playback;
            }
        }
    }
    else
    {
        SelectLocomotionEarlyTransition(input, earlyTransitionTarget);
    }
    std::optional<float> targetStartClipRatio;
    if (earlyTransitionTarget.PhaseSettings && IsPlayedFromPlaybackStart(*earlyTransitionTarget.PhaseSettings))
    {
        targetStartClipRatio = earlyTransitionTarget.PhaseSettings->Playback.StartClipRatio;
    }
    animationController.PrepareEarlyTransition(earlyTransitionTarget.Animation, targetStartClipRatio, GetSecondsUntilPhaseEnd());
}

// 現在のPhaseが終わるまでに接続する規則のAnimationだけを先行表示する。途中のPhaseを表示で飛ばさない。
// 早く開く規則を優先し、同時に開く規則は正式な接続と同じ一覧順で選ぶ。
bool LucianActionController::SelectHeldRuleEarlyTransition(const Input& input, EarlyTransitionTarget& earlyTransitionTarget) const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return false;

    if (!phase->IsTimed()) return false;

    const float phaseRemainingSeconds = std::max(0.0f, GetPhaseDurationSeconds(*phase) - GetCurrentPhaseElapsedSeconds());
    const std::vector<LucianTransitionRule>& rules = GetCurrentTransitionRules();
    const LucianTransitionRule* selectedRule = nullptr;
    float earliestSecondsUntilOpen = phaseRemainingSeconds;
    for (std::size_t ruleIndex = 0; ruleIndex < rules.size(); ++ruleIndex)
    {
        const LucianTransitionRule& rule = rules[ruleIndex];
        if (!IsHeldTransitionInput(rule.Input) || !IsTransitionInputActive(rule, input))
        {
            continue;
        }
        if (!IsTransitionConditionMet(rule, input.Direction) || !IsTransitionHoldSatisfied(rule, ruleIndex))
        {
            continue;
        }
        if (!CanStartAction(rule.Target, input.Direction))
        {
            continue;
        }
        const std::optional<float> secondsUntilOpen = GetSecondsUntilTransitionOpens(rule);
        if (!secondsUntilOpen.has_value())
        {
            continue;
        }
        // Phaseの終わりより後に開く規則と、選んだ規則より早く開かない規則は選ばない。
        const float waitSeconds = secondsUntilOpen.value();
        const bool isAfterPhaseEnd = waitSeconds > phaseRemainingSeconds + 1.0e-6f;
        const bool isNotEarlier = selectedRule && waitSeconds + 1.0e-6f >= earliestSecondsUntilOpen;
        if (isAfterPhaseEnd || isNotEarlier)
        {
            continue;
        }
        if (!m_Character.m_AnimationController.HasAnimationClip(GetFirstPhaseAnimation(rule.Target)))
        {
            continue;
        }
        selectedRule = &rule;
        earliestSecondsUntilOpen = waitSeconds;
    }
    // 地上跳躍が次なら、別の規則を代わりに予告せず、物理更新での開始を待つ。
    if (!selectedRule || selectedRule->Target == ActionState::JumpStart) return false;

    earlyTransitionTarget.Animation = GetFirstPhaseAnimation(selectedRule->Target);
    earlyTransitionTarget.PhaseSettings = nullptr;
    const LucianActionSettings* targetActionSettings = m_Character.m_ActionSettings.Find(selectedRule->Target);
    if (targetActionSettings && !targetActionSettings->Phases.empty())
    {
        earlyTransitionTarget.PhaseSettings = &targetActionSettings->Phases.front();
    }
    return true;
}

// ----- Phaseの進行と終了（各Actionから） -----

bool LucianActionController::IsPhaseFinished() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return false;

    switch (phase->End)
    {
    case LucianPhaseEnd::SlowMotion: return m_SlowMotionRemainingSeconds <= 0.0f;
    case LucianPhaseEnd::Input: return false;
    case LucianPhaseEnd::Grounded: return m_Character.GetMovement().IsGrounded();
    case LucianPhaseEnd::TimeAndStop:
        return m_PhaseElapsedSeconds + 1.0e-6f >= phase->DurationSeconds && m_Character.m_AnimationController.IsAtStopClipRatio();
    // 早く放しても、停止位置までの前段は再生してから次へ進む。
    case LucianPhaseEnd::Hold: return m_HoldReleaseSeconds.has_value() && m_Character.m_AnimationController.IsAtStopClipRatio();
    default: return GetCurrentPhaseElapsedSeconds() + 1.0e-6f >= GetCurrentPhaseDurationSeconds();
    }
}

bool LucianActionController::EnterPhase(std::size_t phaseIndex)
{
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings || phaseIndex >= settings->Phases.size()) return false;

    // Hold Phaseでボタンを押していた時間で、以降の攻撃に使う溜め段階を決める。
    // 放した後に停止位置まで再生した時間は含めない。
    const LucianActionPhaseSettings* currentPhase = GetCurrentPhaseSettings();
    if (currentPhase && currentPhase->End == LucianPhaseEnd::Hold)
    {
        m_ChargeLevelIndex = FindReleasedChargeLevel(*settings);
    }
    const LucianActionPhaseSettings& phase = settings->Phases[phaseIndex];
    LucianAnimationController& animationController = m_Character.m_AnimationController;
    m_Character.m_Playbacks[static_cast<std::size_t>(phase.Animation)] = phase.Playback;
    animationController.ApplyPlaybackToAnimators();
    const bool isSameAnimation = animationController.GetAnimationState() == phase.Animation;
    if (!isSameAnimation)
    {
        if (!animationController.TransitionTo(phase.Animation, MakeAnimationTransition(phase.Animation, &phase))) return false;
    }
    else
    {
        // 同じAnimationは再生と混合を継続し、古い先行表示だけを戻す。
        animationController.CancelEarlyTransition();
    }
    if (phase.Phase == LucianPhase::Recovery || phase.Phase == LucianPhase::Landing)
    {
        m_Character.m_AttackColliders.Close();
    }
    m_ActionPhase = phase.Phase;
    m_HoldReleaseSeconds.reset();
    // 別素材は再生範囲の先頭から始まる。同じ素材の継続でも、Phaseの時計は 0 秒から数える。
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    BeginActionEvents(false);
    // Phaseの切替では入力枠を消さない。次のActionを開始するときだけ消費する。
    return true;
}

// Hold Phaseを押していた時間（放した時点、まだなら今まで）で届いた一番上の溜め段階。届かなければ nullopt。
std::optional<std::size_t> LucianActionController::FindReleasedChargeLevel(const LucianActionSettings& settings) const
{
    const float heldSeconds = m_HoldReleaseSeconds.value_or(GetCurrentPhaseElapsedSeconds());
    std::optional<std::size_t> result;
    for (std::size_t levelIndex = 0; levelIndex < settings.ChargeLevels.size(); ++levelIndex)
    {
        if (heldSeconds + 1.0e-6f >= settings.ChargeLevels[levelIndex].MinSeconds)
        {
            result = levelIndex;
        }
    }
    return result;
}

// 現在のActionが始めた浮遊・分身・引き寄せを止める。状態の切り替えは呼び出し側が行う。
// 次のActionへの切り替え、自然終了と中断、死亡のどれでも通る。Actionごとの後始末はここへ加える。
void LucianActionController::EndCurrentAction(LiftedEnemies liftedEnemies)
{
    m_IsWarpSlashActive = false;
    switch (m_ActionState)
    {
    case ActionState::JustEvade:
    case ActionState::JustParry: StopSlowMotion(); break;
    case ActionState::JustEvadeAttack: EndJustEvadeAttack(liftedEnemies); break;
    case ActionState::AirJustEvadeAttack: m_Character.m_PhantomSwords.End(m_Character.m_Sword); break;
    case ActionState::JustEvadeWarp: EndJustEvadeWarp(); break;
    case ActionState::LaunchRiseAttack: m_Character.GetMovement().StopLift(); break;
    default: break;
    }
}

// Actionを終えて通常状態へ戻す。先行入力も捨てる（冷却を待つ地上ダッシュだけは残す）。
void LucianActionController::FinishAction(bool isKeepingRunCameraShot, LiftedEnemies liftedEnemies)
{
    EndCurrentAction(liftedEnemies);
    EndActionEvents(isKeepingRunCameraShot);
    m_Character.m_AttackColliders.Close();
    StartDashCooldown();
    // ActionのPhaseが終わったことを、Phaseに属するエフェクトへ伝える。
    ++m_PhaseSerial;
    m_DashStartCapsule.reset();
    m_CanCounterFromJustEvade = false;
    m_ActionState = ActionState::Locomotion;
    m_ActionPhase = ActionPhase::Main;
    m_PreviousMoveDirection = Vector3::Zero;
    m_PhaseElapsedSeconds = 0.0f;
    m_PreviousPhaseSeconds = 0.0f;
    m_ChargeLevelIndex.reset();
    m_HoldReleaseSeconds.reset();
    // 冷却中に押した地上ダッシュは、冷却が明けるまで残す。
    if (!m_BufferedAction.has_value() || !IsGroundDash(m_BufferedAction->Rule.Target))
    {
        ClearBufferedAction();
    }
    m_AttackTurnProgress = 1.0f;
}

// ----- 状態と時間の問い合わせ -----

const LucianActionSettings* LucianActionController::GetCurrentActionSettings() const
{
    if (IsExclusive(m_ActionState) || m_ActionState == ActionState::DoubleJump)
    {
        return m_Character.m_ActionSettings.Find(m_ActionState);
    }
    const LucianActionSettingsSet& settings = m_Character.m_ActionSettings;
    switch (m_Character.m_AnimationController.GetAnimationState())
    {
    case Animation::Walk: return &settings.Walk;
    case Animation::Jog: return &settings.Jog;
    case Animation::Run: return &settings.Run;
    case Animation::CombatIdle: return &settings.CombatIdle;
    case Animation::JumpStart: return &settings.JumpStart;
    case Animation::AirIdle: return &settings.AirIdle;
    case Animation::Land: return &settings.Land;
    case Animation::RunToStop: return &settings.RunToStop;
    default: return &settings.Idle;
    }
}

const LucianActionPhaseSettings* LucianActionController::GetCurrentPhaseSettings() const
{
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (settings)
    {
        return settings->FindPhase(m_ActionPhase);
    }
    return nullptr;
}

const LucianActionSettings* LucianActionController::FindAttackSettings() const
{
    switch (m_ActionState)
    {
    case ActionState::AirDroneBeam: return &m_Character.m_ActionSettings.DroneBeam;
    case ActionState::LaunchRiseAttack: return &m_Character.m_ActionSettings.LaunchAttack;
    default: return m_Character.m_ActionSettings.Find(m_ActionState);
    }
}

const LucianActionSettings* LucianActionController::GetAttackPhaseActionSettings() const
{
    if (!IsInNonRecoveryAttackPhase()) return nullptr;

    return FindAttackSettings();
}

LucianAnimationState LucianActionController::GetFirstPhaseAnimation(ActionState actionState) const
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(actionState);
    if (settings && !settings->Phases.empty())
    {
        return settings->Phases.front().Animation;
    }
    return Animation::Count;
}

LucianAnimationState LucianActionController::GetCurrentPhaseAnimation() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase)
    {
        return phase->Animation;
    }
    return Animation::Count;
}

float LucianActionController::GetCurrentPhaseElapsedSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase && phase->End == LucianPhaseEnd::SlowMotion)
    {
        return std::max(0.0f, m_SlowMotionSeconds - m_SlowMotionRemainingSeconds);
    }
    if (phase)
    {
        return m_PhaseElapsedSeconds;
    }
    return 0.0f;
}

float LucianActionController::GetCurrentPhaseDurationSeconds() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase)
    {
        return GetPhaseDurationSeconds(*phase);
    }
    return 0.0f;
}

// Phaseの長さ。SlowMotion は実時間のスロー秒数、Time はゲーム時間の DurationSeconds を使う。
// Animation は再生範囲を再生速度で割った長さで、DurationSeconds があればそれを上限にする。
float LucianActionController::GetPhaseDurationSeconds(const LucianActionPhaseSettings& phase) const
{
    if (phase.End == LucianPhaseEnd::SlowMotion)
    {
        return m_SlowMotionSeconds;
    }
    // ダッシュは放すと短くなる。受付範囲・進度が実際の終了に合うよう、進行中のダッシュPhaseだけ実際の長さを返す。
    if (IsDash(m_ActionState) && &phase == GetCurrentPhaseSettings())
    {
        return m_DashEndSeconds;
    }
    if (phase.End != LucianPhaseEnd::Animation)
    {
        return phase.DurationSeconds;
    }
    const std::shared_ptr<const AnimationClip> clip = m_Character.m_AnimationController.GetClip(phase.Animation);
    if (!clip || clip->TicksPerSecond <= 0.0) return 0.0f;

    return phase.GetDurationSeconds(static_cast<float>(clip->Duration / clip->TicksPerSecond));
}

std::optional<float> LucianActionController::GetTotalActionSeconds() const
{
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings || settings->Phases.empty()) return std::nullopt;

    float totalSeconds = 0.0f;
    for (const LucianActionPhaseSettings& phase : settings->Phases)
    {
        if (!phase.IsTimed()) return std::nullopt;

        totalSeconds += GetPhaseDurationSeconds(phase);
    }
    if (totalSeconds > 0.0f) return totalSeconds;

    return std::nullopt;
}

std::optional<float> LucianActionController::GetActionRatio() const
{
    const std::optional<float> totalActionSeconds = GetTotalActionSeconds();
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!totalActionSeconds.has_value() || !settings) return std::nullopt;

    float actionElapsedSeconds = 0.0f;
    for (const LucianActionPhaseSettings& phase : settings->Phases)
    {
        const float phaseDurationSeconds = GetPhaseDurationSeconds(phase);
        if (phase.Phase == m_ActionPhase)
        {
            actionElapsedSeconds += std::min(GetCurrentPhaseElapsedSeconds(), phaseDurationSeconds);
            break;
        }
        actionElapsedSeconds += phaseDurationSeconds;
    }
    return std::clamp(actionElapsedSeconds / totalActionSeconds.value(), 0.0f, 1.0f);
}

std::optional<float> LucianActionController::GetSecondsUntilPhaseEnd() const
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return std::nullopt;

    // ダッシュ・スローの実際の長さは GetPhaseDurationSeconds が持つ。停止位置で待つPhaseは時間と停止位置の遅い方で終わる。
    std::optional<float> durationSeconds;
    if (phase->IsTimed())
    {
        durationSeconds = GetPhaseDurationSeconds(*phase);
    }
    else if (const std::shared_ptr<const AnimationClip> clip = m_Character.m_AnimationController.GetClip(phase->Animation);
        clip && clip->TicksPerSecond > 0.0)
    {
        durationSeconds = phase->GetFixedEndSeconds(static_cast<float>(clip->Duration / clip->TicksPerSecond));
    }
    if (!durationSeconds) return std::nullopt;

    return std::max(0.0f, *durationSeconds - GetCurrentPhaseElapsedSeconds());
}

const AttackSettings* LucianActionController::GetActiveAttack() const
{
    const LucianActionSettings* settings = FindAttackSettings();
    if (!settings) return nullptr;

    if (m_ChargeLevelIndex.has_value())
    {
        const std::size_t chargeLevelIndex = m_ChargeLevelIndex.value();
        if (chargeLevelIndex < settings->ChargeLevels.size())
        {
            return &settings->ChargeLevels[chargeLevelIndex].Attack;
        }
    }
    return &settings->Attack;
}
