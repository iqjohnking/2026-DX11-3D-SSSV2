#include "Object/Projectile/DroneProjectile.h"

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
#include "Graphics/Particles/ParticleEmitter.h"

#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

DroneProjectile::DroneProjectile(std::shared_ptr<const StaticModel> model, std::shared_ptr<const Shader> shader,
    float radius, const AttackSettings& attack, const CameraInteractionSettings& cameraInteraction,
    CharacterFaction faction, std::shared_ptr<ParticleEmitter> hitEmitter)
    : m_Model(std::move(model)), m_Shader(std::move(shader)), m_HitEmitter(std::move(hitEmitter)), m_Radius(radius), m_Attack(attack),
      m_Faction(faction), m_CameraInteraction(cameraInteraction)
{
    Collider collider;
    collider.type = ColliderType::Sphere;
    collider.kind = ColliderKind::Attack;
    collider.IsCameraShape = true;
    collider.sphere.Radius = radius;
    collider.Attack = attack;
    m_AttackColliderId = AddCollider(std::move(collider)).GetId();
}

void DroneProjectile::Fire(const Vector3& position, const Vector3& velocity, float lifetimeSeconds)
{
    GetTransform().SetPosition(position);
    if (Collider* collider = FindCollider(m_AttackColliderId))
    {
        collider->sphere.Center = position;
    }
    Launch(velocity, lifetimeSeconds);
}

void DroneProjectile::Update(float deltaTime)
{
    if (IsDestroyRequested() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance();
    if (!objects || !collision) return;

    const float seconds = std::min(deltaTime, std::max(0.0f, GetRemainingSeconds()));
    if (seconds <= 0.0f)
    {
        objects->Remove(*this);
        return;
    }
    const Segment trace{GetTransform().GetPosition(), GetTransform().GetPosition() + GetVelocity() * seconds};
    float stageT = 1.0f;
    const bool isHitStage = collision->RaycastStage(trace, stageT);
    GetTransform().SetPosition(Vector3::Lerp(trace.StartPoint, trace.EndPoint, isHitStage ? stageT : 1.0f));
    AdvanceLifetime(seconds);
    if (Collider* collider = FindCollider(m_AttackColliderId))
    {
        collider->sphere.Center = GetTransform().GetPosition();
    }
    CollisionSystem::SweptAttack sweep;
    sweep.Id = m_AttackColliderId;
    sweep.OwnerObjectId = GetId();
    sweep.Path = trace;
    sweep.Radius = m_Radius;
    sweep.IsHitStage = isHitStage;
    sweep.StageT = stageT;
    sweep.Attack = m_Attack;
    sweep.CanHit = [faction = m_Faction](const ObjectBase& object, const Collider& shape)
    {
        const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
        return target && target->IsAlive() && IsHostile(faction, target->GetFaction()) && shape.kind == ColliderKind::Hurt;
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
        GetTransform().SetPosition(event.OwnCollider.sphere.Center);
        m_IsCharacterHit = true;
        // 効果は相手の体の中心軸から、当たった側へ外向きに出す。
        const HitEffectPlacement placement = PlaceHitEffect(event.OtherCollider, event.OwnCollider.sphere.Center, MakeBounceDirection(velocity));
        EmitHitEffect(placement.Position, placement.Direction, knockbackVelocity);
        if (const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance())
        {
            objects->Remove(*this);
        }
    };
    // 壁や寿命で終わるフレームも、その手前の命中判定が済むまで回収しない。
    sweep.OnComplete = [this, isHitStage]
    {
        // 地形の命中は、手前のキャラクターへの命中が無かった場合だけ特效を出す。
        if (isHitStage && !m_IsCharacterHit)
        {
            EmitHitEffect(GetTransform().GetPosition(), MakeBounceDirection(GetVelocity()), Vector3::Zero);
        }
        if (isHitStage || GetRemainingSeconds() <= 0.0f)
        {
            if (const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance())
            {
                objects->Remove(*this);
            }
        }
    };
    collision->SubmitSweptAttack(std::move(sweep));
}

void DroneProjectile::EmitHitEffect(const Vector3& position, const Vector3& direction, const Vector3& inheritedVelocity)
{
    if (!m_HitEmitter) return;

    m_HitEmitter->SetDirection(direction);
    m_HitEmitter->SetVelocity(inheritedVelocity);
    m_HitEmitter->EmitAt(position);
}

void DroneProjectile::Draw()
{
    if (!m_Model || !m_Shader || !m_Model->IsValid()) return;

    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(
        m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    const Matrix world = Matrix::CreateScale(m_Radius) * Matrix::CreateTranslation(GetTransform().GetPosition());
    ModelRenderer::Draw(*m_Model, *m_Shader, world, ModelAppearance{}, settings);
}
