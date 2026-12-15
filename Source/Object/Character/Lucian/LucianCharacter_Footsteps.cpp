// LucianCharacter の足音・足跡・土煙。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <memory>
#include <string>

#include "Graphics/Passes/FootprintMap.h"
#include "Audio/SoundManager.h"
#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"

void LucianCharacter::QueueFootstep(std::string_view sound, const std::string& dust)
{
    if (m_IsActionPresentationActive && !m_PresentationInput.IsWalkRequested) return;
    m_FootstepEvents.push_back({std::string(sound), dust});
}

void LucianCharacter::HandleFootsteps(const Vector3& position, const FootprintStepSettings& settings, FootprintMap* map)
{
    if (m_FootstepEvents.empty()) return;
    if (m_AnimationController.IsPreviewing())
    {
        m_FootstepEvents.clear();
        return;
    }

    // タイトルの歩行は足跡だけを残し、足音と砂煙は出さない。
    const std::shared_ptr<SoundManager> sounds = m_IsActionPresentationActive ? nullptr : SoundManager::GetInstance();
    for (const FootstepEvent& event : m_FootstepEvents)
    {
        if (sounds)
        {
            sounds->PlayOneShot(event.Sound);
        }
        if (map)
        {
            map->AddStamp({DirectX::SimpleMath::Vector2(position.x, position.z), settings.Radius, settings.Strength});
        }
        if (m_IsActionPresentationActive)
        {
            continue;
        }

        if (ParticleEffect* dust = m_ActionEffects.FindFootstepDust(event.Dust))
        {
            EmitGroundDust(*dust, position);
        }
    }
    m_FootstepEvents.clear();
}

void LucianCharacter::OnFootprintContact(const Vector3& position, FootprintContact contact)
{
    if (m_AnimationController.IsPreviewing() || m_IsActionPresentationActive) return;

    ParticleEffect* dust = nullptr;
    switch (contact)
    {
    case FootprintContact::Landing:
        dust = m_LandingFootEffect.get();
        break;
    case FootprintContact::PushOff:
        dust = m_DashFootEffect.get();
        break;
    }
    if (dust)
    {
        EmitGroundDust(*dust, position);
    }
}

void LucianCharacter::EmitGroundDust(ParticleEffect& dust, const Vector3& position)
{
    // 水平の向きだけを使う。ローカル +Z は主役の後ろ、+Y は世界の上。
    const float yaw = GetWorldRotation().y;
    dust.SetRotation(DirectX::SimpleMath::Quaternion::CreateFromAxisAngle(Vector3::Up, yaw));

    // 接地で決まった高さを基準に、凹みと同じ XZ の面に合わせる。縁で真下に面がなければ接地位置を使う。
    const float radius = GetMovement().GetCapsule().Radius;
    const StageCollisionData& collision = CollisionSystem::GetInstance()->CollectStageCollision();
    EnvironmentSurfaceQuery::SurfaceHit surface;
    if (EnvironmentSurfaceQuery::CastDown(collision, position, position.y + radius, position.y - radius, surface))
    {
        dust.EmitAt(surface.Position);
    }
    else
    {
        dust.EmitAt(position);
    }
}
