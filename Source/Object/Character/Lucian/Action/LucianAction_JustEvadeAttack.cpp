#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <cmath>

#include "Collision/CollisionSystem.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

using Vector3 = DirectX::SimpleMath::Vector3;

bool LucianActionController::BeginJustEvadeAttack()
{
    if (!BeginActionAnimation(ActionState::JustEvadeAttack)) return false;

    // 反撃が正式に始まったら、残りのスローを解除する。
    StopSlowMotion();

    InitializeActionState(ActionState::JustEvadeAttack);
    ResetForActionStart();
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    EnterSwordAttack(Vector3::Zero);
    const LucianJustEvadeAttackSettings& settings = m_Character.m_JustEvadeAttackSettings;
    const float seconds = GetCurrentPhaseDurationSeconds();
    m_JustEvadeTargetIds.clear();
    const Vector3 origin = m_Character.GetTransform().GetPosition();
    for (const std::shared_ptr<ObjectBase>& object : m_Character.m_Objects.GetObjects())
    {
        CharacterBase* target = dynamic_cast<CharacterBase*>(object.get());
        if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) continue;

        Vector3 offset = target->GetTransform().GetPosition() - origin;
        if (std::abs(offset.y) > settings.VerticalRange) continue;

        offset.y = 0.0f;
        if (offset.LengthSquared() > settings.Radius * settings.Radius) continue;

        const Segment trace{origin + Vector3::Up * target->GetMovement().GetCapsule().Radius,
            target->GetTransform().GetPosition() + Vector3::Up * target->GetMovement().GetCapsule().Radius};
        float hitT = 1.0f;
        if (m_Character.m_Collision.RaycastStage(trace, hitT) && hitT < 1.0f) continue;

        target->StartLift(settings.RiseHeight, seconds);
        m_JustEvadeTargetIds.push_back(target->GetId());
    }
    m_Character.GetMovement().StartLift(settings.RiseHeight, seconds);
    // 反撃の間は、本体の剣を隠して分身だけを振る。
    m_Character.m_SwordSlashes.Begin(seconds, true, m_Character.m_Sword);
    BeginActionEvents(true);
    return true;
}

void LucianActionController::ApplyJustEvadeAttackMovement(const StageCollisionData& collision, float deltaTime)
{
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, Vector3::Zero, false, deltaTime);
}

void LucianActionController::HitJustEvadeArea()
{
    const AttackSettings* attack = GetActiveAttack();
    if (!attack) return;

    for (std::uint64_t id : m_JustEvadeTargetIds)
    {
        ObjectBase* object = m_Character.m_Objects.FindObject(id);
        CharacterBase* target = dynamic_cast<CharacterBase*>(object);
        if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) continue;

        Vector3 direction = target->GetTransform().GetPosition() - m_Character.GetTransform().GetPosition();
        direction.y = 0.0f;
        if (direction.LengthSquared() <= 1.0e-6f)
        {
            direction = Vector3::Forward;
        }
        direction.Normalize();
        target->TakeHit({*attack, direction});
    }
}

void LucianActionController::EndJustEvadeAttack()
{
    m_Character.GetMovement().StopLift();
    m_Character.m_SwordSlashes.End(m_Character.m_Sword);
    for (std::uint64_t id : m_JustEvadeTargetIds)
    {
        ObjectBase* object = m_Character.m_Objects.FindObject(id);
        CharacterBase* target = dynamic_cast<CharacterBase*>(object);
        if (target)
        {
            target->StopLift();
        }
    }
    m_JustEvadeTargetIds.clear();
}

void LucianActionController::UpdateJustEvadeAttack()
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}
