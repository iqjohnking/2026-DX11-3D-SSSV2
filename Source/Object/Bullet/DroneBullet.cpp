#include "Object/Bullet/DroneBullet.h"

#include "Graphics/Model/ModelRenderer.h"
#include "Graphics/Material/ModelAppearance.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/StaticModel.h"
#include "Graphics/Particles/ParticleEffect.h"

#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

DroneBullet::DroneBullet(std::shared_ptr<const StaticModel> model,
    std::shared_ptr<const Shader> shader, float radius, const AttackSettings& attack, const CameraInteractionSettings& cameraInteraction,
    CharacterFaction faction, std::shared_ptr<ParticleEffect> hitEffect)
    : m_Model(std::move(model)), m_Shader(std::move(shader)), m_HitEffect(std::move(hitEffect)), m_Radius(radius), m_Attack(attack),
      m_Faction(faction), m_CameraInteraction(cameraInteraction)
{
    Collider collider;
    collider.shape = ColliderShape::Sphere;
    collider.type = ColliderType::Hitbox;
    collider.IsCameraShape = true;
    collider.sphere.Radius = radius;
    collider.Attack = attack;
    m_AttackColliderId = AddCollider(std::move(collider)).GetId();
}

// ===== 毎フレーム =====

void DroneBullet::Update(float deltaTime)
{
    if (IsDestroyRequested() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    ObjectManager& objects = *ObjectManager::GetInstance();
    CollisionSystem& collision = *CollisionSystem::GetInstance();
    const float seconds = std::min(deltaTime, std::max(0.0f, GetRemainingSeconds()));
    if (seconds <= 0.0f)
    {
        objects.Remove(*this);
        return;
    }
    const Segment trace{GetWorldPosition(), GetWorldPosition() + GetVelocity() * seconds};
    float stageT = 1.0f;
    const bool isHitStage = collision.RaycastStage(trace, stageT);
    SetWorldPosition(Vector3::Lerp(trace.StartPoint, trace.EndPoint, isHitStage ? stageT : 1.0f));
    AdvanceLifetime(seconds);
    OnTransformApplied();
    CollisionSystem::SweptAttack sweep;
    sweep.Id = m_AttackColliderId;
    sweep.OwnerObjectId = GetId();
    sweep.Path = trace;
    sweep.Radius = GetWorldRadius();
    sweep.IsHitStage = isHitStage;
    sweep.StageT = stageT;
    sweep.Attack = m_Attack;
    sweep.CanHit = [faction = m_Faction](const ObjectBase& object, const Collider& shape)
    {
        const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
        return target && target->IsAlive() && IsHostile(faction, target->GetFaction()) && shape.type == ColliderType::Hurtbox;
    };
    sweep.OnHit = [this, velocity = GetVelocity()](const CollisionEvent& event)
    {
        CharacterBase* target = dynamic_cast<CharacterBase*>(event.Other);
        Vector3 knockbackVelocity = Vector3::Zero;
        if (target)
        {
            HitInfo hit{event.OwnCollider.Attack, velocity};
            target->TakeHit(hit);
            knockbackVelocity = target->GetMovement().GetKnockbackVelocity();
            if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
            {
                sounds->PlayOneShot("DroneHit");
            }
        }
        SetWorldPosition(event.OwnCollider.sphere.Center);
        m_IsCharacterHit = true;
        // 効果は相手の体の中心軸から、当たった側へ外向きに出す。
        const HitEffectPlacement placement = PlaceHitEffect(event.OtherCollider, event.OwnCollider.sphere.Center, MakeBounceDirection(velocity));
        EmitHitEffect(placement.Position, placement.Direction, knockbackVelocity);
        ObjectManager::GetInstance()->Remove(*this);
    };
    // 壁や寿命で終わるフレームも、その手前の命中判定が済むまで回収しない。
    sweep.OnComplete = [this, isHitStage]
    {
        // 地形の命中は、手前のキャラクターへの命中が無かった場合だけ特效を出す。
        if (isHitStage && !m_IsCharacterHit)
        {
            EmitHitEffect(GetWorldPosition(), MakeBounceDirection(GetVelocity()), Vector3::Zero);
        }
        if (isHitStage || GetRemainingSeconds() <= 0.0f)
        {
            ObjectManager::GetInstance()->Remove(*this);
        }
    };
    collision.SubmitSweptAttack(std::move(sweep));
}

void DroneBullet::Draw()
{
    if (!m_Model || !m_Shader || !m_Model->IsValid()) return;

    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(
        m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    const Transform pose = GetWorldTransform();
    const Matrix world = Matrix::CreateScale(GetWorldRadius()) * pose.GetRotationMatrix() * Matrix::CreateTranslation(pose.GetPosition());
    ModelRenderer::Draw(*m_Model, *m_Shader, world, ModelAppearance{}, settings);
}

// ===== 細部 =====

void DroneBullet::Fire(const Vector3& position, const Vector3& velocity, float lifetimeSeconds)
{
    SetWorldPosition(position);
    OnTransformApplied();
    Launch(velocity, lifetimeSeconds);
}

float DroneBullet::GetWorldRadius() const
{
    return m_Radius * GetWorldTransform().GetLargestScale();
}

void DroneBullet::OnTransformApplied()
{
    if (Collider* collider = FindCollider(m_AttackColliderId))
    {
        collider->sphere = {GetWorldPosition(), GetWorldRadius()};
    }
}

void DroneBullet::EmitHitEffect(const Vector3& position, const Vector3& direction, const Vector3& inheritedVelocity)
{
    if (!m_HitEffect) return;

    m_HitEffect->SetDirection(direction);
    m_HitEffect->SetVelocity(inheritedVelocity);
    m_HitEffect->EmitAt(position);
}
