#include "Object/Projectile/ProjectileBase.h"

#include <cmath>

#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"

#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

void ProjectileBase::Launch(const Vector3& velocity, float lifetimeSeconds)
{
    m_Velocity = velocity;
    m_RemainingSeconds = lifetimeSeconds;
}

void ProjectileBase::Update(float deltaTime)
{
    if (IsDestroyRequested() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    Transform& transform = GetTransform();
    Segment trace;
    trace.StartPoint = transform.GetPosition();
    trace.EndPoint = trace.StartPoint + m_Velocity * deltaTime;
    // 一フレームで壁を抜けないよう、移動区間を地形へ照合して命中点で止める。
    float hitT = 1.0f;
    bool isHitStage = false;
    if (const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance())
    {
        isHitStage = collision->RaycastStage(trace, hitT) && hitT < 1.0f;
    }
    transform.SetPosition(Vector3::Lerp(trace.StartPoint, trace.EndPoint, isHitStage ? hitT : 1.0f));
    m_RemainingSeconds -= deltaTime;
    if (!isHitStage && m_RemainingSeconds > 0.0f) return;

    if (const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance())
    {
        objects->Remove(*this);
    }
}
