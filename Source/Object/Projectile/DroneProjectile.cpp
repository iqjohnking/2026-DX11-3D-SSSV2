#include "Object/Projectile/DroneProjectile.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/StaticModel.h"

#include "Object/Character/CharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

DroneProjectile::DroneProjectile(std::shared_ptr<const StaticModel> model, std::shared_ptr<const Shader> shader,
    float radius, const AttackSettings& attack, const CameraInteractionSettings& cameraInteraction)
    : m_Model(std::move(model)), m_Shader(std::move(shader)), m_Radius(radius), m_Attack(attack),
      m_CameraInteraction(cameraInteraction)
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

CharacterBase* DroneProjectile::FindEnemyOnSegment(const ObjectManager& objects, const Segment& segment,
    float radius, float& outHitT)
{
    CharacterBase* nearest = nullptr;
    outHitT = 1.0f;
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        CharacterBase* enemy = dynamic_cast<CharacterBase*>(object.get());
        if (!enemy || !enemy->IsAlive() || enemy->IsDestroyRequested() ||
            enemy->GetFaction() != CharacterBase::Faction::Enemy)
        {
            continue;
        }
        for (const Collider& collider : enemy->GetColliders())
        {
            if (!collider.IsEnabled || collider.kind != ColliderKind::Hurt || collider.type != ColliderType::Cylinder)
            {
                continue;
            }
            BoundingCylinder bounds = collider.cylinder;
            bounds.Radius += radius;
            bounds.Height += radius * 2.0f;
            float hitT = 1.0f;
            if (CollisionSegmentCylinder(segment, bounds, &hitT) && (!nearest || hitT < outHitT))
            {
                nearest = enemy;
                outHitT = hitT;
            }
        }
    }
    return nearest;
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
    sweep.CanHit = [](const ObjectBase& object, const Collider& shape)
    {
        const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
        return target && target->IsAlive() && target->GetFaction() == CharacterBase::Faction::Enemy && shape.kind == ColliderKind::Hurt;
    };
    sweep.OnHit = [this, velocity = GetVelocity()](const CollisionEvent& event)
    {
        CharacterBase* target = dynamic_cast<CharacterBase*>(event.Other);
        if (target)
        {
            HitInfo hit{event.OwnCollider.Attack, velocity};
            hit.IsFromPlayer = true;
            target->TakeHit(hit);
            if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
            {
                sounds->Play("DroneHit");
            }
        }
        GetTransform().SetPosition(event.OwnCollider.sphere.Center);
        if (const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance())
        {
            objects->Remove(*this);
        }
    };
    // 壁や寿命で終わるフレームも、その手前の命中判定が済むまで回収しない。
    sweep.OnComplete = [this, isHitStage]
    {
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

void DroneProjectile::Draw()
{
    if (!m_Model || !m_Shader || !m_Model->IsValid()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    m_Shader->SetGpu();
    renderer->BindToonForDraw();
    renderer->BindObjectAlphaDither(m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    const Matrix world = Matrix::CreateScale(m_Radius) * Matrix::CreateTranslation(GetTransform().GetPosition());
    m_Model->Draw(world, InstanceOverride{});
}
