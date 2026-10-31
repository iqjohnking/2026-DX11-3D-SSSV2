#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;

namespace
{
    // 通常移動の速さを目標へ近づける。停止・低速からは歩法の StartSpeed で踏み出し、Acceleration で目標まで上げる。
    // 目標より速いとき（Run から Walk へ、閃避の直後など）は Deceleration で下げる。0 はどちらも即座に目標へ。
    float StepLocomotionSpeed(float current, float target, const LucianActionSettings& gait, float deltaTime)
    {
        if (current < target)
        {
            current = std::max(current, std::min(gait.StartSpeed, target));
            return (gait.Acceleration > 0.0f) ? std::min(current + gait.Acceleration * deltaTime, target) : target;
        }
        return (gait.Deceleration > 0.0f) ? std::max(current - gait.Deceleration * deltaTime, target) : target;
    }

    float GetHorizontalSpeed(const Vector3& velocity)
    {
        return Vector3(velocity.x, 0.0f, velocity.z).Length();
    }
}

// 地上ジャンプは要求だけを立てる。速度と表示は、この後の移動更新で一度だけ適用する。
bool LucianActionController::BeginJumpStart()
{
    if (IsExclusive(m_State))
    {
        FinishAction();
    }
    m_BufferedAction.reset();
    m_IsGroundJumpRequested = true;
    return true;
}

// 二段ジャンプは同じ素材でも再始動する。地上ジャンプ用の初期化へは通さない。
bool LucianActionController::BeginDoubleJump()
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
    m_State = ActionState::DoubleJump;
    m_Phase = ActionPhase::Main;
    m_PhaseElapsedSeconds = m_PreviousPhaseSeconds = 0.0f;
    BeginActionEvents(true);
    return true;
}

// 戦闘待機は表示だけを切り替え、動作時計と先行入力は引き継ぐ。
bool LucianActionController::BeginCombatIdle()
{
    if (!BeginActionAnimation(ActionState::CombatIdle, false)) return false;
    InitializeActionState(ActionState::CombatIdle);
    m_CanDashStartRun = false;
    m_Character.SetMode(Mode::Combat);
    BeginActionEvents(true);
    return true;
}

// 通常状態は主に UpdateLocomotionState が選ぶ。開始要求を受けた場合も従来の初期化を保つ。
bool LucianActionController::BeginLocomotionAction(ActionState action)
{
    if (!BeginActionAnimation(action)) return false;
    InitializeActionState(action);
    m_CanDashStartRun = false;
    ResetActionTiming();
    BeginActionEvents(true);
    return true;
}

// 地上で動作が終わった後の表示。前衝刺の Run 接続意図も同じ規則で読む。
LucianAnimationState LucianActionController::GetGroundAnimation(const Input& input) const
{
    const bool isMoving = IsDirectionPresent(input.Direction);
    const bool isRun = !input.IsWalkRequested && (input.IsRunRequested || m_IsRunning ||
        (m_State == ActionState::DashForward && m_CanDashStartRun));
    // 地上で動作が終わった後に表示する通常状態。
    return (!isMoving) ? (m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle) :
        input.IsWalkRequested ? Animation::Walk : isRun ? Animation::Run : Animation::Jog;
}

// 通常状態の先行表示。正式な跳躍・着地・収刀の時刻は変更しない。
void LucianActionController::PreviewLocomotion(const Input& input, std::optional<Animation>& next) const
{
    const LucianAnimationController& animation = m_Character.m_Animation;
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (!movement.IsGrounded() && animation.GetState() == Animation::JumpStart)
    {
        next = Animation::AirIdle;
    }
    else if (movement.IsGrounded() && animation.GetState() == Animation::Land)
    {
        next = GetGroundAnimation(input);
    }
    else if (animation.GetState() == Animation::CombatIdle && !IsDirectionPresent(input.Direction) && movement.IsGrounded())
    {
        next = Animation::Idle;
    }
}

void LucianActionController::ApplyMovement(
    float deltaTime,
    const StageCollisionData& stageCollision,
    const MovementInput& locomotionInput,
    float attackMoveSpeed)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    // 空中動作は自身の移動だけを行う。通常移動の旋回・レール補正・ジャンプ先行入力は適用しない。
    if (IsAirAction(m_State))
    {
        if (m_State == ActionState::AirHeavyAttack)
        {
            ApplyAirHeavyAttackMovement(stageCollision, deltaTime);
        }
        else if (m_State == ActionState::AirAttack)
        {
            ApplyAirAttackMovement(stageCollision, deltaTime);
        }
        else
        {
            ApplyPodHoldMovement(stageCollision, locomotionInput, deltaTime);
        }
        if (movement.IsGrounded())
        {
            m_HasUsedDoubleJump = false;
        }
        m_LocomotionSpeed = GetHorizontalSpeed(movement.GetVelocity());
        return;
    }
    const LucianActionSettings& groundSpeed = locomotionInput.IsWalkRequested ? m_Character.m_ActionSettings.Walk :
        locomotionInput.IsRunRequested ? m_Character.m_ActionSettings.Run : m_Character.m_ActionSettings.Jog;
    const AreaMovementMode areaMode = movement.GetAreaMovementSettings().Mode;
    const bool isAxisConstrained = areaMode == AreaMovementMode::SideAxis || areaMode == AreaMovementMode::Rail;
    bool isRailAlignRequested = false;
    // 通常移動は歩法ごとの踏み出し・加減速と、V1 の曲線旋回。空中には既存の速度上限を適用する。
    const bool isAirSpeedUsed = !movement.IsGrounded() || locomotionInput.IsJumpRequested;
    const float speed = isAirSpeedUsed ? std::min(groundSpeed.MaxSpeed, m_Character.m_ActionSettings.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const LucianAnimationController::RootMotionDelta rootMotion = m_Character.m_Animation.ConsumeRootMotionDelta();
    // 崖の制限は正式な動作設定から決める。表示中のアニメーションは参照しない。
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    bool canFallOffLedge = phase && phase->IsLedgeFallAllowed;
    // 動作は水平速度だけを決める。停止・収刀・取消後に前の速度を残さない。
    Vector3 velocity = Vector3::Zero;
    bool isLocomotionVelocity = false;
    if (m_State == ActionState::RunTurn180)
    {
        velocity = UpdateRunTurnVelocity(rootMotion.Translation, rootMotion.Yaw, deltaTime);
    }
    else if (IsDash(m_State))
    {
        velocity = UpdateDashVelocity(deltaTime);
    }
    else if (m_State == ActionState::SpinAttack)
    {
        velocity = UpdateSpinAttackVelocity();
    }
    else if (IsInAttackSwing())
    {
        velocity = UpdateAttackVelocity(attackMoveSpeed, deltaTime);
    }
    else if (!locomotionInput.IsMovementLocked && locomotionInput.IsMoving)
    {
        isRailAlignRequested = true;
        const LucianActionPhaseSettings* groundPhase = groundSpeed.FindPhase(LucianPhase::Main);
        canFallOffLedge = groundPhase && groundPhase->IsLedgeFallAllowed;
        Vector3 direction = locomotionInput.Direction;
        direction.y = 0.0f;
        direction.Normalize();
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        const float targetYaw = std::atan2(-direction.x, -direction.z);
        const float maxTurn = DirectX::XMConvertToRadians(groundSpeed.TurnDegreesPerSecond) * deltaTime;
        float movementYaw = targetYaw;
        float speedScale = 1.0f;
        if (movement.IsGrounded() && !isAxisConstrained && IsDirectionPresent(m_PreviousMoveDirection))
        {
            const float previousYaw = std::atan2(-m_PreviousMoveDirection.x, -m_PreviousMoveDirection.z);
            float turnDelta = std::remainder(targetYaw - previousYaw, DirectX::XM_2PI);
            if (std::abs(std::abs(turnDelta) - DirectX::XM_PI) < 0.001f)
            {
                turnDelta = DirectX::XM_PI * m_LastTurnSign;
            }
            else if (std::abs(turnDelta) > 0.001f)
            {
                m_LastTurnSign = (turnDelta > 0.0f) ? 1.0f : -1.0f;
            }
            movementYaw = previousYaw + std::clamp(turnDelta, -maxTurn, maxTurn);
            direction = Vector3(-std::sin(movementYaw), 0.0f, -std::cos(movementYaw));
            const float turnAmount = std::min(std::abs(turnDelta) / DirectX::XM_PIDIV2, 1.0f);
            speedScale = 1.0f - (1.0f - groundSpeed.MinimumTurnSpeedScale) * turnAmount;
        }
        float facingDelta = std::remainder(movementYaw - rotation.y, DirectX::XM_2PI);
        if (std::abs(std::abs(facingDelta) - DirectX::XM_PI) < 0.001f)
        {
            facingDelta = DirectX::XM_PI * m_LastTurnSign;
        }
        rotation.y += std::clamp(facingDelta, -maxTurn * 2.0f, maxTurn * 2.0f);
        m_Character.GetTransform().SetRotation(rotation);
        if (movement.IsGrounded() && isAxisConstrained)
        {
            const float remainingYaw = std::remainder(targetYaw - rotation.y, DirectX::XM_2PI);
            speedScale = std::max(std::cos(remainingYaw), 0.0f);
        }
        isLocomotionVelocity = true;
        m_LocomotionSpeed = StepLocomotionSpeed(m_LocomotionSpeed, speed, groundSpeed, deltaTime);
        m_LocomotionDeceleration = groundSpeed.Deceleration;
        m_LocomotionDirection = direction;
        velocity = direction * m_LocomotionSpeed * speedScale;
        m_PreviousMoveDirection = direction;
    }
    else
    {
        m_PreviousMoveDirection = Vector3::Zero;
        // 動作のない通常状態で入力を放したときだけ、最後の歩法の Deceleration で滑って止まる。0 は即座に止まる。
        if (!IsExclusive(m_State) && m_LocomotionDeceleration > 0.0f)
        {
            isLocomotionVelocity = true;
            m_LocomotionSpeed = std::max(m_LocomotionSpeed - m_LocomotionDeceleration * deltaTime, 0.0f);
            velocity = m_LocomotionDirection * m_LocomotionSpeed;
        }
    }
    if (!isLocomotionVelocity)
    {
        // 動作・停止の速さを引き継ぐ。通常移動へ戻ったときは、この速さから加減速する。
        m_LocomotionSpeed = GetHorizontalSpeed(velocity);
    }
    movement.Update(
        m_Character.GetTransform(),
        stageCollision,
        velocity,
        locomotionInput.IsJumpRequested,
        deltaTime,
        m_IsDoubleJumpRequested ? std::optional<float>(m_Character.m_ActionSettings.DoubleJump.JumpVelocity) : std::nullopt,
        canFallOffLedge,
        isRailAlignRequested);
    m_IsDoubleJumpRequested = false;
    if (movement.IsGrounded())
    {
        m_HasUsedDoubleJump = false;
    }
    // 着地前に押した跳躍の先行入力は、着地した更新の終了判定（TryConsumeBufferedAction）で始まる。
    if (movement.HasJumpedThisFrame())
    {
        m_BufferedAction.reset();
    }
}

bool LucianActionController::UpdateLocomotionState(float deltaTime, const MovementInput& locomotionInput)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();

    if (IsExclusive(m_State))
    {
        m_CombatIdleSeconds = 0.0f;
        if (m_State == ActionState::AirHeavyAttack)
        {
            UpdateAirHeavyAttack();
            return false;
        }
        else if (m_State == ActionState::AirAttack)
        {
            if (!LandAirAttack(locomotionInput.Direction)) return false;
        }
        else if (m_State == ActionState::PodHold)
        {
            if (!LandPodHold()) return false;
        }
        else
        {
            if (movement.IsGrounded()) return false;
            FinishAction();
        }
    }
    // 空中ジャンプも DidJumpThisFrame を立てる。二段ジャンプは BeginAction で開始済みなので、地上ジャンプとして再開しない。
    const bool isGroundJumpStarted = movement.HasJumpedThisFrame() && !movement.HasDoubleJumpedThisFrame();
    const Animation current = m_Character.m_Animation.GetState();
    const Animation idle = m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle;
    Animation next = (!locomotionInput.IsMoving) ? idle : locomotionInput.IsWalkRequested ? Animation::Walk :
        locomotionInput.IsRunRequested ? Animation::Run : Animation::Jog;
    if (movement.HasJumpedThisFrame())
    {
        next = Animation::JumpStart;
    }
    else if (!movement.IsGrounded())
    {
        next = (current == Animation::JumpStart && !IsPhaseFinished()) ? Animation::JumpStart : Animation::AirIdle;
    }
    else if (movement.HasLandedThisFrame())
    {
        next = Animation::Land;
    }
    else if (!locomotionInput.IsMoving && current == Animation::Land && !IsPhaseFinished())
    {
        next = Animation::Land;
    }
    // 戦闘待機を連続して再生した時間だけを数え、走行・空中・着地中は収刀しない。
    if (next == Animation::CombatIdle)
    {
        m_CombatIdleSeconds = (current == Animation::CombatIdle) ? m_CombatIdleSeconds + deltaTime : 0.0f;
        if (m_CombatIdleSeconds >= m_Character.m_ActionSettings.CombatIdle.TimeoutSeconds)
        {
            m_Character.SetMode(Mode::Normal);
            next = Animation::Idle;
        }
    }
    else
    {
        m_CombatIdleSeconds = 0.0f;
    }
    // 次の表示に対応する動作の段階。跳躍・着地は動作時計を持つため、開始位置もこの段階で決める。
    const LucianActionPhaseSettings* nextPhase = m_Character.m_ActionSettings.FindAnimationPhase(next);
    if (next == Animation::JumpStart && m_State == ActionState::DoubleJump && !isGroundJumpStarted)
    {
        if (const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main))
        {
            nextPhase = phase;
        }
    }
    if (nextPhase)
    {
        m_Character.m_Playbacks[static_cast<std::size_t>(next)] = nextPhase->Playback;
    }
    bool isAnimationStarted = false;
    // 着地直後の再跳躍も別の動作。同じ素材でも、二段ジャンプの時間と設定を引き継がない。
    if (isGroundJumpStarted && current == next)
    {
        isAnimationStarted = m_Character.m_Animation.PlayStateImmediately(next);
    }
    else
    {
        isAnimationStarted = m_Character.m_Animation.TransitionTo(next, MakeTransition(next, nextPhase));
    }
    if (isAnimationStarted && (current != next || isGroundJumpStarted))
    {
        m_Phase = ActionPhase::Main;
        m_PhaseElapsedSeconds = 0.0f;
        m_PreviousPhaseSeconds = 0.0f;
    }
    // 動作終了時の切替では今回の移動方向がまだない。閃避から引き継いだ走行方向を保持する。
    if (next == Animation::Run && locomotionInput.IsMoving && movement.IsGrounded() &&
        IsDirectionPresent(m_PreviousMoveDirection))
    {
        m_PreviousRunDirection = m_PreviousMoveDirection;
        m_PreviousRunDirection.Normalize();
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    else if (!movement.IsGrounded())
    {
        m_RunDirectionMemorySeconds = 0.0f;
    }
    // 待機と移動・ジャンプを記録する。CombatIdle は移動を妨げない。
    const bool isPlayingDoubleJump = m_State == ActionState::DoubleJump && next == Animation::JumpStart && !isGroundJumpStarted;
    if (isAnimationStarted && !isPlayingDoubleJump)
    {
        m_State = (next == Animation::JumpStart) ? ActionState::JumpStart : (next == Animation::AirIdle) ?
            ActionState::Airborne : (next == Animation::Land) ? ActionState::Landing : (next == Animation::CombatIdle) ?
            ActionState::CombatIdle : ActionState::Locomotion;
    }
    const bool isStarted = isAnimationStarted && (current != next || isGroundJumpStarted);
    if (isStarted)
    {
        BeginActionEvents(true);
    }
    return isStarted;
}
