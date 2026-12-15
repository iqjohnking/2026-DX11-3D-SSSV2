// LucianCharacter の勝利演出、アニメーションのプレビュー、行動の展示。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <cmath>
#include <optional>

#include "Collision/Collider.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Object/Character/VictoryAnimationSettings.h"

#if defined(_DEBUG)
bool LucianCharacter::StartAnimationPreview(LucianAnimationState fromAnimation)
{
    if (!IsAlive() || !m_AnimationController.HasAnimationClip(fromAnimation)) return false;

    m_ActionController.CancelActionAndStopMovement();
    return m_AnimationController.StartPreview(fromAnimation);
}
#endif

bool LucianCharacter::BeginVictory(const VictoryAnimationSettings& settings)
{
    if (!IsAlive() || !m_AnimationController.PlayVictory(settings.Name, settings.BlendSeconds, settings.Speed)) return false;

    m_ActionController.CancelActionAndStopMovement();
    m_ActionEffects.Stop();
    m_Drone.StopFiring();
    m_LockOn.Clear();
    m_JustEvadeMessageRemainingSeconds = 0.0f;
    m_PostEvadeInvincibilityRemainingSeconds = 0.0f;
    m_HitInvincibilityRemainingSeconds = 0.0f;
    m_ActionController.StopSlowMotion();
    m_AttackColliders.ClearHitTargets();
    SetInputEnabled(false);
    SetGameplayCamera(nullptr);
    UpdateAttackColliders();
    return true;
}

void LucianCharacter::UpdateVictory(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f || !IsAlive()) return;

    const StageCollisionData& stage = CollisionSystem::GetInstance()->CollectStageCollision();
    // 空中で触れても地形には着地させる。戦闘入力・攻撃イベント・射撃は更新しない。
    GetMovement().Update(*this, stage, {}, deltaTime);
    m_AnimationController.Update(deltaTime);
    m_AnimationController.ApplyFootIK(GetMovement().IsGrounded(), GetWorldTransform(), stage, deltaTime);
    UpdateSecondaryMotion(deltaTime);
    UpdateWeapons(deltaTime);
    if (Collider* body = FindCollider(m_BodyColliderId))
    {
        body->capsule = GetMovement().GetCapsule();
    }
    UpdateAttackColliders();
    UpdateCombatColliders();
}

LucianCharacter::ActionResult LucianCharacter::UpdateActionPresentation(const LucianActionController::Input& input,
    std::optional<ActionState> action, const Vector3& direction, float deltaTime)
{
    m_IsActionPresentationActive = true;
    m_PresentationInput = input;
    m_PresentationAction = action;
    m_PresentationDirection = direction;
    m_PresentationActionResult = ActionResult::Rejected;
    // Game が通常操作を無効にしていても、この更新内では演出の Action 要求を受ける。
    SetGameInputEnabled(true);
    UpdateFrame(deltaTime, deltaTime);
    SetGameInputEnabled(false);
    m_PresentationAction.reset();
    return m_PresentationActionResult;
}

#if defined(_DEBUG)
void LucianCharacter::StopAnimationPreview()
{
    if (!IsAlive())
    {
        m_AnimationController.StopPreview(m_AnimationController.GetAnimationState());
        return;
    }
    m_ActionController.CancelActionAndStopMovement();
    m_AnimationController.StopPreview(IsCombatModeActive() ? LucianAnimationState::CombatIdle : LucianAnimationState::Idle);
}
#endif

bool LucianCharacter::CanBeginVictory(const VictoryAnimationSettings& settings) const
{
    return m_AnimationController.IsVictoryAnimationAvailable(settings.Name);
}

void LucianCharacter::SetPresentationWalkEnabled(bool isEnabled)
{
    m_PresentationInput = {};
    if (!isEnabled) return;

    // タイトルのループ時に子機だけが前の終点から飛んでこないようにする。
    const float yaw = GetWorldRotation().y;
    m_Drone.SnapToFollowPosition(GetWorldPosition(), yaw);
    const Matrix rotation = Matrix::CreateRotationY(yaw);
    m_PresentationInput.Direction = Vector3::TransformNormal(Vector3::Forward, rotation);
    m_PresentationInput.IsWalkRequested = true;
}

void LucianCharacter::ResetActionPresentation(const Transform& transform)
{
    m_IsActionPresentationActive = true;
    m_PresentationInput = {};
    m_ActionController.CancelActionAndStopMovement();
    m_ActionEffects.Stop();
    SetWorldTransform(transform);
    SetMode(Mode::Combat);
}
