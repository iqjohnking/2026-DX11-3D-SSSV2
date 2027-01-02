/// @file
/// @brief 回って踏み込みながら子機を弓に見立てて引き絞り、手を放して光線を撃ち、構えを解くまでを進める。回転と踏み込みは素材が持つ。
/// 空中版は姿勢の素材と移動だけが違い、進行・狙い・光線は地上版と共用する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 開始 =====

// 方向入力があればその向き、なければ今の正面を狙う。敵をロックしていれば TurnToDroneBeamTarget が敵を優先する。
bool LucianActionController::BeginDroneBeam(ActionState actionState, const Vector3& direction)
{
    if (!BeginActionAnimation(actionState)) return false;

    if (m_ActionState == ActionState::JustEvade)
    {
        StopSlowMotion();
        // ダッシュの途中の角度ではなく、ダッシュを始めたときの向きから始める。混合元の姿勢は見た目の向きを保つ。
        const Matrix worldBeforeTurn = m_Character.GetWorldMatrix();
        Vector3 rotation = m_Character.GetWorldRotation();
        rotation.y = m_ActionStartYaw;
        m_Character.SetWorldRotation(rotation);
        m_Character.m_AnimationController.RebaseBlendSource(worldBeforeTurn * m_Character.GetWorldMatrix().Invert());
    }
    InitializeActionState(actionState);
    m_HasRunIntent = false;
    ResetForActionStart();
    m_IsAirAttackHopRequested = false;
    m_AttackMoveDirection = HasDirection(direction) ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 引き絞る → 放つ → 構えを解く の順に進む。光線は放つ段階の HitboxOn イベントが撃つ。
void LucianActionController::UpdateDroneBeam(const Input&)
{
    if (!IsPhaseFinished()) return;

    if (m_ActionPhase == LucianPhase::Charge)
    {
        EnterPhase(1);
    }
    else if (m_ActionPhase == LucianPhase::Main)
    {
        EnterPhase(2);
    }
    else
    {
        FinishAction();
    }
}

// その場に止まり、引き絞っている間だけ狙う相手へ向き続ける。放した後は向きを変えない。
void LucianActionController::MoveDroneBeam(MoveStep& step)
{
    m_PreviousMoveDirection = Vector3::Zero;
    TurnToDroneBeamTarget(step.DeltaTime);
}

// 引き絞る間は DecelerationSeconds で上下も水平も止まり、その高さに浮く。
// 放した瞬間の AirHop イベントで後ろ上へ押され、放つ段階の間は FallSpeed を下降速度の上限にする。
void LucianActionController::MoveAirDroneBeam(MoveStep& step)
{
    TurnToDroneBeamTarget(step.DeltaTime);
    CharacterMovementComponent& movement = m_Character.GetMovement();
    const LucianActionSettings& settings = m_Character.m_ActionSettings.AirDroneBeam;
    Vector3 velocity = movement.GetVelocity();
    CharacterMovementComponent::MoveRequest request;
    if (m_ActionPhase == LucianPhase::Charge)
    {
        float remainingRatio = 0.0f;
        if (m_PhaseElapsedSeconds < settings.DecelerationSeconds)
        {
            // 前回の残り時間に対する割合を掛け、開始時の速さから一定の減速で止める。
            remainingRatio = (settings.DecelerationSeconds - m_PhaseElapsedSeconds) / (settings.DecelerationSeconds - m_PreviousPhaseSeconds);
        }
        velocity *= remainingRatio;
        request.VerticalVelocity = velocity.y;
    }
    else if (m_IsAirAttackHopRequested)
    {
        velocity = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_Character.GetWorldRotation().y)) * settings.MaxSpeed;
        request.VerticalVelocity = settings.JumpVelocity;
    }
    else
    {
        const float speed = std::hypot(velocity.x, velocity.z);
        const float nextSpeed = std::max(speed - settings.Deceleration * step.DeltaTime, 0.0f);
        const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
        if (phase && phase->FallSpeed > 0.0f && velocity.y <= -phase->FallSpeed)
        {
            request.VerticalVelocity = -phase->FallSpeed;
        }
        velocity *= speed > 0.0f ? nextSpeed / speed : 0.0f;
    }
    m_IsAirAttackHopRequested = false;
    velocity.y = 0.0f;
    request.HorizontalVelocity = velocity;
    movement.Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 低い位置で始めても光線は最後まで撃つ。撃ち終えてから接地していれば、この更新で着地へ移る。
bool LucianActionController::CheckGroundAirDroneBeam(const MovementInput&)
{
    if (m_ActionPhase != LucianPhase::Recovery || !m_Character.GetMovement().IsGrounded()) return true;

    FinishAction();
    return false;
}

// ===== 細部 =====

void LucianActionController::TurnToDroneBeamTarget(float deltaTime)
{
    if (m_ActionPhase != LucianPhase::Charge) return;

    // 2D の区域ではロックしていなくても、右スティックで決めた子機の狙いへ向く。
    std::optional<Vector3> aimPosition = m_Character.GetLockOnTargetPosition();
    if (!aimPosition && m_Character.GetMovement().GetAreaMovementSettings().Mode != AreaMovementMode::Free3D)
    {
        aimPosition = m_Character.m_Drone.GetAimPosition();
    }
    Vector3 direction = aimPosition ? *aimPosition - m_Character.GetWorldPosition() : m_AttackMoveDirection;
    direction.y = 0.0f;
    if (!HasDirection(direction)) return;

    const float maxTurn = DirectX::XMConvertToRadians(m_Character.m_ActionSettings.DroneBeam.TurnDegreesPerSecond) * deltaTime;
    Vector3 rotation = m_Character.GetWorldRotation();
    const float turnDelta = std::remainder(std::atan2(-direction.x, -direction.z) - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(turnDelta, -maxTurn, maxTurn);
    m_Character.SetWorldRotation(rotation);
}

std::optional<std::pair<float, float>> LucianActionController::GetDroneBeamChargeSeconds() const
{
    if (!IsDroneBeamAiming()) return std::nullopt;

    const float totalSeconds = GetCurrentActionSettings()->Phases[0].DurationSeconds;
    const bool isCharging = m_ActionPhase == LucianPhase::Charge;
    return std::pair{isCharging ? std::min(m_PhaseElapsedSeconds, totalSeconds) : totalSeconds, totalSeconds};
}
