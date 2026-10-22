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
    bool HasDirection(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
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
    const LucianActionSettings& groundSpeed = locomotionInput.Walk ? m_Character.m_ActionSettings.Walk :
        locomotionInput.Run ? m_Character.m_ActionSettings.Run : m_Character.m_ActionSettings.Jog;
    const AreaMovementMode areaMode = movement.GetAreaMovementSettings().Mode;
    const bool axisConstrained = areaMode == AreaMovementMode::SideAxis || areaMode == AreaMovementMode::Rail;
    bool railAlignRequested = false;
    // 通常移動は V1 の固定速度と曲線旋回。空中には既存の速度上限を適用する。
    const bool useAirSpeed = !movement.IsGrounded() || locomotionInput.JumpRequested;
    const float speed = useAirSpeed ? std::min(groundSpeed.MaxSpeed, m_Character.m_ActionSettings.AirIdle.MaxSpeed) :
        groundSpeed.MaxSpeed;
    const LucianAnimationController::RootMotionDelta rootMotion = m_Character.m_Animation.ConsumeRootMotionDelta();
    // 崖の制限は正式な動作設定から決める。表示中のアニメーションは参照しない。
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    bool allowLedgeFall = phase && phase->AllowLedgeFall;
    // 動作は水平速度だけを決める。停止・収刀・取消後に前の速度を残さない。
    Vector3 velocity = Vector3::Zero;
    if (m_State == State::RunTurn180) velocity = UpdateRunTurnVelocity(rootMotion.Translation, rootMotion.Yaw, deltaTime);
    else if (IsDash(m_State)) velocity = UpdateDashVelocity(deltaTime);
    else if (IsInAttackSwing()) velocity = UpdateAttackVelocity(attackMoveSpeed, deltaTime);
    else if (!locomotionInput.MovementLocked && locomotionInput.Moving)
    {
        railAlignRequested = true;
        const LucianActionPhaseSettings* groundPhase = groundSpeed.FindPhase(LucianPhase::Main);
        allowLedgeFall = groundPhase && groundPhase->AllowLedgeFall;
        Vector3 direction = locomotionInput.Direction;
        direction.y = 0.0f;
        direction.Normalize();
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        const float targetYaw = std::atan2(-direction.x, -direction.z);
        const float maxTurn = DirectX::XMConvertToRadians(groundSpeed.TurnDegreesPerSecond) * deltaTime;
        float movementYaw = targetYaw;
        float speedScale = 1.0f;
        if (movement.IsGrounded() && !axisConstrained && HasDirection(m_PreviousMoveDirection))
        {
            const float previousYaw = std::atan2(-m_PreviousMoveDirection.x, -m_PreviousMoveDirection.z);
            float turnDelta = std::remainder(targetYaw - previousYaw, DirectX::XM_2PI);
            if (std::abs(std::abs(turnDelta) - DirectX::XM_PI) < 0.001f)
                turnDelta = DirectX::XM_PI * m_LastTurnSign;
            else if (std::abs(turnDelta) > 0.001f)
                m_LastTurnSign = (turnDelta > 0.0f) ? 1.0f : -1.0f;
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
        if (movement.IsGrounded() && axisConstrained)
        {
            const float remainingYaw = std::remainder(targetYaw - rotation.y, DirectX::XM_2PI);
            speedScale = std::max(std::cos(remainingYaw), 0.0f);
        }
        velocity = direction * speed * speedScale;
        m_PreviousMoveDirection = direction;
    }
    else m_PreviousMoveDirection = Vector3::Zero;
    movement.Update(
        m_Character.GetTransform(),
        stageCollision,
        velocity,
        locomotionInput.JumpRequested,
        deltaTime,
        m_DoubleJumpRequested ? std::optional<float>(m_Character.m_ActionSettings.DoubleJump.JumpVelocity) : std::nullopt,
        allowLedgeFall,
        railAlignRequested);
    m_DoubleJumpRequested = false;
    if (movement.IsGrounded()) m_HasUsedDoubleJump = false;
    if (movement.DidJumpThisFrame())
        m_BufferedAction.reset();
    else if (m_BufferedAction && m_BufferedAction->Target == State::JumpStart &&
        !IsExclusive(m_State) && CanStartGroundJump())
    {
        // 着地したフレームで初速だけ適用する。deltaTime を二度進めない。
        movement.Update(m_Character.GetTransform(), stageCollision, movement.GetVelocity(), true, 0.0f);
        if (movement.DidJumpThisFrame()) m_BufferedAction.reset();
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
    const bool groundJumpStarted = movement.DidJumpThisFrame() && !movement.DidDoubleJumpThisFrame();
    const Animation current = m_Character.m_Animation.GetState();
    const Animation idle = m_Character.IsCombatModeActive() ? Animation::CombatIdle : Animation::Idle;
    Animation next = (!locomotionInput.Moving) ? idle : locomotionInput.Walk ? Animation::Walk :
        locomotionInput.Run ? Animation::Run : Animation::Jog;
    if (movement.DidJumpThisFrame()) next = Animation::JumpStart;
    else if (!movement.IsGrounded())
        next = (current == Animation::JumpStart && !IsPhaseFinished()) ? Animation::JumpStart : Animation::AirIdle;
    else if (movement.DidLandThisFrame()) next = Animation::Land;
    else if (!locomotionInput.Moving && current == Animation::Land && !IsPhaseFinished()) next = Animation::Land;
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
        m_CombatIdleSeconds = 0.0f;
    const LucianPlaybackSettings* playback = m_Character.m_ActionSettings.FindPlayback(next);
    if (next == Animation::JumpStart && m_State == State::DoubleJump && !groundJumpStarted)
    {
        const LucianActionPhaseSettings* phase = m_Character.m_ActionSettings.DoubleJump.FindPhase(LucianPhase::Main);
        if (phase) playback = &phase->Playback;
    }
    if (playback) m_Character.m_Playbacks[static_cast<std::size_t>(next)] = *playback;
    bool animationStarted = false;
    if (groundJumpStarted)
    {
        // 着地直後の再跳躍も別の動作。同じ素材でも、二段ジャンプの時間と設定を引き継がない。
        if (current == next)
            animationStarted = m_Character.m_Animation.PlayStateImmediately(next);
        else
        {
            AnimationTransitionSettings transition = m_Character.m_Animation.GetTransitionSettings(current, next);
            // 物理側では跳躍済みなので、表示の Exit Time でもう一度待たない。
            transition.StartMode = AnimationTransitionStartMode::Immediate;
            animationStarted = m_Character.m_Animation.TransitionTo(next, transition);
        }
    }
    else animationStarted = m_Character.m_Animation.TransitionTo(next);
    if (animationStarted && (current != next || groundJumpStarted))
    {
        m_Phase = ActionPhase::Main;
        m_PhaseElapsedSeconds = 0.0f;
        m_PreviousPhaseSeconds = 0.0f;
    }
    // 動作終了時の切替では今回の移動方向がまだない。閃避から引き継いだ走行方向を保持する。
    if (next == Animation::Run && locomotionInput.Moving && movement.IsGrounded() &&
        m_PreviousMoveDirection.LengthSquared() > 1.0e-6f)
    {
        m_PreviousRunDirection = m_PreviousMoveDirection;
        m_PreviousRunDirection.Normalize();
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    else if (!movement.IsGrounded()) m_RunDirectionMemorySeconds = 0.0f;
    // 待機と移動・ジャンプを記録する。CombatIdle は移動を妨げない。
    const bool playingDoubleJump = m_State == State::DoubleJump && next == Animation::JumpStart && !groundJumpStarted;
    if (animationStarted && !playingDoubleJump)
        m_State = (next == Animation::JumpStart) ? State::JumpStart : (next == Animation::AirIdle) ?
            State::Airborne : (next == Animation::Land) ? State::Landing : (next == Animation::CombatIdle) ?
            State::CombatIdle : State::Locomotion;
    const bool started = animationStarted && (current != next || groundJumpStarted);
    if (started) BeginActionEvents(true);
    return started;
}
