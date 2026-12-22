/// @file
/// @brief 子機を弓に見立てて引き絞り、手を放して光線を撃ち、構えを解くまでを進める。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 開始 =====

// 方向入力があればその向き、なければ今の正面を狙う。敵をロックしていれば MoveDroneBeam が敵を優先する。
bool LucianActionController::BeginDroneBeam(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DroneBeam)) return false;

    InitializeActionState(ActionState::DroneBeam);
    m_HasRunIntent = false;
    ResetForActionStart();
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

    const float maxTurn = DirectX::XMConvertToRadians(m_Character.m_ActionSettings.DroneBeam.TurnDegreesPerSecond) * step.DeltaTime;
    Vector3 rotation = m_Character.GetWorldRotation();
    const float turnDelta = std::remainder(std::atan2(-direction.x, -direction.z) - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(turnDelta, -maxTurn, maxTurn);
    m_Character.SetWorldRotation(rotation);
}

// ===== 細部 =====

std::optional<std::pair<float, float>> LucianActionController::GetDroneBeamChargeSeconds() const
{
    if (!IsDroneBeamAiming()) return std::nullopt;

    const float totalSeconds = m_Character.m_ActionSettings.DroneBeam.Phases[0].DurationSeconds;
    const bool isCharging = m_ActionPhase == LucianPhase::Charge;
    return std::pair{isCharging ? std::min(m_PhaseElapsedSeconds, totalSeconds) : totalSeconds, totalSeconds};
}
