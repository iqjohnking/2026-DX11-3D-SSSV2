/// @file
/// @brief 地上重攻撃の溜め、放した段階での詰め寄りと斬撃を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

namespace
{
    Vector3 Horizontal(Vector3 value)
    {
        value.y = 0.0f;
        return value;
    }
}

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginHeavyAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::HeavyAttack)) return false;

    InitializeActionState(ActionState::HeavyAttack);
    m_HasRunIntent = false;
    m_IsHeavyRushing = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 溜めを放したら振りへ進み、振りが自身のPhase設定の長さに達したら終える。
// 溜めきって放した段階に詰め寄り（rushSpeed）があれば、構えのまま敵の手前まで詰めてから振る（居合）。
void LucianActionController::UpdateHeavyAttack(const Input& input)
{
    if (m_ActionPhase == LucianPhase::Charge)
    {
        if (m_IsHeavyRushing)
        {
            if (IsHeavyRushArrived())
            {
                m_IsHeavyRushing = false;
                EnterPhase(1);
            }
            return;
        }
        if (!IsPhaseFinished()) return;

        if (!BeginHeavyRush(input.Direction))
        {
            EnterPhase(1);
        }
        return;
    }
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// 詰め寄りの間は相手へ向かって進み、それ以外は他の攻撃と同じ（揮刀中は旋回と前進、収刀中は止まる）。
void LucianActionController::MoveHeavyAttack(MoveStep& step)
{
    if (IsHeavyRushing())
    {
        m_Character.m_IsRushDustActiveThisFrame = step.DeltaTime > 0.0f;
        m_Character.m_HasGroundPushedOffThisFrame =
            m_Character.m_IsRushDustActiveThisFrame && m_HeavyRushSeconds == 0.0f;
        step.Velocity = UpdateHeavyRushVelocity(step.DeltaTime);
        return;
    }
    MoveSwordAttack(step);
}

// ===== 細部 =====

// 放した段階に詰め寄りがあり、相手がまだ振りの届く距離より遠ければ詰め寄りを始める。始めなければ false（すぐ振る）。
bool LucianActionController::BeginHeavyRush(const Vector3& moveDirection)
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(ActionState::HeavyAttack);
    if (!settings) return false;

    const std::optional<std::size_t> levelIndex = FindReleasedChargeLevel(*settings);
    if (!levelIndex) return false;

    const LucianChargeLevelSettings& level = settings->ChargeLevels[*levelIndex];
    if (level.RushSpeed <= 0.0f || level.RushMaxDistance <= 0.0f) return false;

    // ロック先も方向入力もなければ、詰め寄りを始める時点の正面へ進む。
    Vector3 direction = Vector3::TransformNormal(Vector3::Forward,
        DirectX::SimpleMath::Matrix::CreateRotationY(m_Character.GetWorldRotation().y));
    const std::optional<Vector3> target = m_Character.GetLockOnTargetPosition();
    const Vector3 horizontalMoveDirection = Horizontal(moveDirection);
    const bool hasManualDirection = !target && HasDirection(horizontalMoveDirection);
    if (target)
    {
        const Vector3 toTarget = Horizontal(*target - m_Character.GetWorldPosition());
        if (toTarget.Length() <= level.RushStopDistance) return false;
        direction = toTarget;
    }
    else if (hasManualDirection)
    {
        direction = horizontalMoveDirection;
    }
    direction = Horizontal(direction);
    direction.Normalize();
    if (hasManualDirection)
    {
        // 振りに移っても、詰め寄りで選んだ方向を使う。
        m_AttackMoveDirection = direction;
        m_AttackTurnProgress = 1.0f;
    }
    m_HeavyRushDirection = direction;
    m_HeavyRushSpeed = level.RushSpeed;
    m_HeavyRushMaxDistance = level.RushMaxDistance;
    m_HeavyRushStopDistance = level.RushStopDistance;
    m_HeavyRushSeconds = 0.0f;
    m_IsHeavyRushing = true;
    Vector3 rotation = m_Character.GetWorldRotation();
    rotation.y = std::atan2(-direction.x, -direction.z);
    m_Character.SetWorldRotation(rotation);
    // 詰め寄りの間だけ出すエフェクト。このPhaseに属させ、振りへ移ってPhaseが変わると止まる。
    if (!level.RushEffect.empty())
    {
        m_StartedEffects.push_back({level.RushEffect, Vector3(0.0f, 1.0f, 0.0f), m_ActionEventSerial, m_PhaseSerial});
    }
    return true;
}

// 相手の手前（RushStopDistance）に着いたか、最長距離を走るだけの時間が過ぎたら振りへ移る。
// 時間で区切るので、壁に阻まれて進めなくても止まり続けない。
bool LucianActionController::IsHeavyRushArrived() const
{
    if (m_HeavyRushSpeed <= 0.0f) return true;
    if (m_HeavyRushSeconds * m_HeavyRushSpeed >= m_HeavyRushMaxDistance) return true;

    const std::optional<Vector3> target = m_Character.GetLockOnTargetPosition();
    return target && Horizontal(*target - m_Character.GetWorldPosition()).Length() <= m_HeavyRushStopDistance;
}

// ロック中は動く相手へ向け直す。ロックしていなければ開始時の向きのまま一直線に詰める。
Vector3 LucianActionController::UpdateHeavyRushVelocity(float deltaTime)
{
    if (m_HeavyRushSpeed <= 0.0f) return Vector3::Zero;

    m_HeavyRushSeconds += deltaTime;
    if (const std::optional<Vector3> locked = m_Character.GetLockOnTargetPosition())
    {
        Vector3 toTarget = Horizontal(*locked - m_Character.GetWorldPosition());
        if (toTarget.LengthSquared() > 1.0e-6f)
        {
            toTarget.Normalize();
            m_HeavyRushDirection = toTarget;
            Vector3 rotation = m_Character.GetWorldRotation();
            rotation.y = std::atan2(-toTarget.x, -toTarget.z);
            m_Character.SetWorldRotation(rotation);
        }
    }
    return m_HeavyRushDirection * m_HeavyRushSpeed;
}

// Hold Phaseを続ける入力。Actionを始めたボタンが押され続けている間だけ true。
// Hold Phaseを持てるActionは LucianActionSettingsSet::IsValid が限定する。Hold を許すActionを増やすときは、ここにそのActionのボタンを追加する。
bool LucianActionController::IsHoldInputHeld(const Input& input) const
{
    switch (m_ActionState)
    {
    case ActionState::HeavyAttack: return input.IsHeavyAttackHeld;
    default: return false;
    }
}
