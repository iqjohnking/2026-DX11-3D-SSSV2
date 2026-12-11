#include "Object/Trigger/GoalObject.h"

#include <utility>

#include "Object/Character/PlayableCharacterBase.h"

using namespace DirectX::SimpleMath;

GoalObject::GoalObject(const Vector3& size, std::weak_ptr<PlayableCharacterBase> player, bool isVisible)
    : m_Visual(size.x, size.y, size.z), m_Player(std::move(player)), m_IsVisible(isVisible)
{
    RequireUprightTransform();
    Collider trigger;
    trigger.shape = ColliderShape::OBB;
    trigger.type = ColliderType::Sensor;
    m_TriggerId = AddCollider(std::move(trigger)).GetId();
    UpdateTrigger();
}

bool GoalObject::Initialize(std::string& error)
{
    return m_Visual.Initialize(error);
}

bool GoalObject::SetSize(const Vector3& size, std::string& error)
{
    if (!m_Visual.SetSize(size, error)) return false;

    UpdateTrigger();
    return true;
}

void GoalObject::OnTransformApplied()
{
    UpdateTrigger();
}

void GoalObject::Update(float)
{
    UpdateTrigger();
}

#if defined(_DEBUG)
bool GoalObject::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Visual.GetEditorModelBounds(outBounds, outWorld)) return false;
    outWorld = GetWorldMatrix();
    return true;
}
#endif

void GoalObject::Draw()
{
    if (!m_IsVisible) return;

    m_Visual.DrawAt(GetWorldMatrix(), FindCollider(m_TriggerId));
}

void GoalObject::DrawShadow()
{
    if (!m_IsVisible) return;

    m_Visual.DrawShadowAt(GetWorldMatrix());
}

void GoalObject::UpdateTrigger()
{
    if (Collider* trigger = FindCollider(m_TriggerId))
    {
        const Vector3 size = Vector3(m_Visual.GetWidth(), m_Visual.GetHeight(), m_Visual.GetDepth()) * GetWorldScale();
        trigger->obb = SetOBB(GetWorldRotation(), GetWorldPosition(), size.x, size.y, size.z);
    }
}

void GoalObject::OnTriggerEnter(const CollisionEvent& event)
{
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock(); player && player->IsAlive() && event.OtherObjectId == player->GetId() && event.OtherCollider.type == ColliderType::Body)
    {
        m_IsPlayerTouching = true;
    }
}

void GoalObject::OnTriggerExit(const CollisionEvent& event)
{
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock(); player && event.OtherObjectId == player->GetId() && event.OtherCollider.type == ColliderType::Body)
    {
        m_IsPlayerTouching = false;
    }
}

bool GoalObject::IsPlayerTouching() const
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const Collider* trigger = FindCollider(m_TriggerId);
    if (!IsActive() || !m_IsPlayerTouching || !player || !player->IsAlive() || !trigger || !trigger->IsEnabled) return false;

    // Editor の移動や無効化が、前フレームの接触通知より先でも取り違えない。
    for (const Collider& body : player->GetColliders())
    {
        if (body.IsEnabled && body.type == ColliderType::Body && IsColliding(*trigger, body)) return true;
    }
    return false;
}
