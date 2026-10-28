#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include "LucianCharacter.h"

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

namespace
{
    bool IsDirectionPresent(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
}

void LucianActionController::ApplyMovement(
    float deltaTime,
    const StageCollisionData& stageCollision,
    const MovementInput& locomotionInput,
    float attackMoveSpeed)
{
    using namespace DirectX::SimpleMath;
    CharacterMovementComponent& movement = m_Character.GetMovement();
    if (m_State == State::AirHeavyAttack)
    {
        // 空中版には C の水平前進やレール補正を適用しない。
        UpdateAttackVelocity(0.0f, deltaTime);
        ApplyAirHeavyAttackMovement(stageCollision, deltaTime);
        return;
    }
    const LucianActionSettings& groundSpeed = locomotionInput.IsWalkRequested ? m_Character.m_ActionSettings.Walk :
        locomotionInput.IsRunRequested ? m_Character.m_ActionSettings.Run : m_Character.m_ActionSettings.Jog;
    const AreaMovementMode areaMode = movement.GetAreaMovementSettings().Mode;
    const bool isAxisConstrained = areaMode == AreaMovementMode::SideAxis || areaMode == AreaMovementMode::Rail;
    bool isRailAlignRequested = false;
    // 通常移動は V1 の固定速度と曲線旋回。空中には既存の速度上限を適用する。
    const bool isAirSpeedUsed = !movement.IsGrounded() || locomotionInput.IsJumpRequested;
    const float speed = isAirSpeedUsed ? std::min(groundSpeed.MaxSpeed, m_Character.m_ActionSettings.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const LucianAnimationController::RootMotionDelta rootMotion = m_Character.m_Animation.ConsumeRootMotionDelta();
    // 崖の制限は正式な動作設定から決める。表示中のアニメーションは参照しない。
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    bool canFallOffLedge = phase && phase->IsLedgeFallAllowed;
    // 動作は水平速度だけを決める。停止・収刀・取消後に前の速度を残さない。
    Vector3 velocity = Vector3::Zero;
    if (m_State == State::RunTurn180)
    {
        velocity = UpdateRunTurnVelocity(rootMotion.Translation, rootMotion.Yaw, deltaTime);
    }
    else if (IsDash(m_State))
    {
        velocity = UpdateDashVelocity(deltaTime);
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
        velocity = direction * speed * speedScale;
        m_PreviousMoveDirection = direction;
    }
    else
    {
        m_PreviousMoveDirection = Vector3::Zero;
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
    if (movement.HasJumpedThisFrame())
    {
        m_BufferedAction.reset();
    }
    else if (m_BufferedAction && m_BufferedAction->Target == State::JumpStart &&
        !IsExclusive(m_State) && CanStartGroundJump())
    {
        // 着地したフレームで初速だけ適用する。deltaTime を二度進めない。
        movement.Update(m_Character.GetTransform(), stageCollision, movement.GetVelocity(), true, 0.0f);
        if (movement.HasJumpedThisFrame())
        {
            m_BufferedAction.reset();
        }
    }

}

bool LucianActionController::UpdateLocomotionState(float deltaTime, const MovementInput& locomotionInput)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();

    if (IsExclusive(m_State))
    {
        m_CombatIdleSeconds = 0.0f;
        if (m_State == State::AirHeavyAttack)
        {
            UpdateAirHeavyAttack(deltaTime);
            return false;
        }
        else
        {
            if (movement.IsGrounded()) return false;
            FinishAction();
        }
    }
    // 空中ジャンプも DidJumpThisFrame を立てる。二段ジャンプは TryStart で開始済みなので、地上ジャンプとして再開しない。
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
    if (next == Animation::JumpStart && m_State == State::DoubleJump && !isGroundJumpStarted)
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
        m_PreviousMoveDirection.LengthSquared() > 1.0e-6f)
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
    const bool isPlayingDoubleJump = m_State == State::DoubleJump && next == Animation::JumpStart && !isGroundJumpStarted;
    if (isAnimationStarted && !isPlayingDoubleJump)
    {
        m_State = (next == Animation::JumpStart) ? State::JumpStart : (next == Animation::AirIdle) ?
            State::Airborne : (next == Animation::Land) ? State::Landing : (next == Animation::CombatIdle) ?
            State::CombatIdle : State::Locomotion;
    }
    const bool isStarted = isAnimationStarted && (current != next || isGroundJumpStarted);
    if (isStarted)
    {
        BeginActionEvents(true);
    }
    return isStarted;
}
