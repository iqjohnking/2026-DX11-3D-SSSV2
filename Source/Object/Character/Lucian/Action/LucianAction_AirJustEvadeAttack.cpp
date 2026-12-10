/// @file
/// @brief 空中精密回避の反撃。敵を少し引き寄せてから連続で斬る。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyBase.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

using DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginAirJustEvadeAttack()
{
    if (!BeginActionAnimation(ActionState::AirJustEvadeAttack)) return false;

    StopSlowMotion();
    InitializeActionState(ActionState::AirJustEvadeAttack);
    ResetForActionStart();
    m_HasRunIntent = false;
    m_HasStartedAirCounterSlashes = false;
    EnterSwordAttack(Vector3::Zero);

    const LucianAirCounterPullSettings& pull = m_Character.m_ActionSettings.AirCounterPull;
    const BoundingCapsule& playerBody = m_Character.GetMovement().GetCapsule();
    const Vector3 center = (playerBody.StartPoint + playerBody.EndPoint) * 0.5f;
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance();
    if (objects && collision)
    {
        for (const std::shared_ptr<ObjectBase>& object : objects->GetObjects())
        {
            EnemyBase* enemy = dynamic_cast<EnemyBase*>(object.get());
            if (!enemy || !enemy->IsActive() || !enemy->IsAlive() || !m_Character.IsEnemyOf(*enemy)) continue;

            CharacterMovementComponent& movement = enemy->GetMovement();
            const BoundingCapsule& body = movement.GetCapsule();
            const Vector3 targetCenter = (body.StartPoint + body.EndPoint) * 0.5f;
            const Vector3 towardCenter = center - targetCenter;
            const float distance = towardCenter.Length();
            if (distance <= pull.StopDistance || distance > pull.Radius) continue;

            float hitT = 1.0f;
            if (collision->RaycastStage({targetCenter, center}, hitT) && hitT < 1.0f) continue;

            const float travel = std::min(pull.Distance, distance - pull.StopDistance);
            movement.StartPull(towardCenter * (travel / distance), pull.Seconds);
        }
    }
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム =====

void LucianActionController::UpdateAirJustEvadeAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
        return;
    }

    const float elapsed = GetCurrentPhaseElapsedSeconds();
    if (!m_HasStartedAirCounterSlashes && elapsed >= m_Character.m_ActionSettings.AirCounterPull.Seconds)
    {
        m_HasStartedAirCounterSlashes = true;
        const float remainingSeconds = GetCurrentPhaseDurationSeconds() - elapsed;
        m_Character.m_SwordSlashes.Begin(remainingSeconds, true, m_Character.m_Sword);
    }
}

void LucianActionController::MoveAirJustEvadeAttack(MoveStep& step)
{
    CharacterMovementComponent::MoveRequest request;
    request.VerticalVelocity = 0.0f;
    m_Character.GetMovement().Update(m_Character, step.StageCollision, request, step.DeltaTime);
}
