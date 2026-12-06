#include "Scene/Stage/Flow/StageDoor.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Object/ObjectBase.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    std::string SmokeContext(const StageDoorDefinition& definition)
    {
        return "Level.doors \"" + definition.Id + "\".smokeEffect";
    }
}

bool StageDoor::PreloadResources(const StageDoorDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    if (!ParticleEffectPresets::Preload(definition.SmokeEffect, cancelled, error))
    {
        error = SmokeContext(definition) + ": " + error;
        return false;
    }
    return true;
}

bool StageDoor::Initialize(const StageDoorDefinition& definition, std::string& error)
{
    ParticleEffectData data;
    if (!ParticleEffectPresets::Load(definition.SmokeEffect, data, error))
    {
        error = SmokeContext(definition) + ": " + error;
        return false;
    }
    if (!data.IsLooping)
    {
        error = SmokeContext(definition) + " must name a looping effect.";
        return false;
    }
    std::vector<std::unique_ptr<ParticleEffect>> effects;
    for (const Vector3& position : definition.SmokePositions)
    {
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>(ParticleManager::GetInstance());
        if (!effect->Initialize(data, error))
        {
            error = SmokeContext(definition) + ": " + error;
            return false;
        }
        effect->SetPosition(position);
        effects.push_back(std::move(effect));
    }
    m_Definition = definition;
    m_SmokeEffects = std::move(effects);
    m_Door.reset();
    m_Elapsed = 0.0f;
    m_IsOpening = false;
    return true;
}

void StageDoor::Open(std::weak_ptr<ObjectBase> door)
{
    const std::shared_ptr<ObjectBase> object = door.lock();
    if (!object || !object->IsActive()) return;

    m_Door = std::move(door);
    m_ClosedTransform = object->GetTransform();
    m_Elapsed = 0.0f;
    m_IsOpening = true;
    // 煙の発射元は床の継ぎ目に固定し、扉が沈んでも一緒に下げない。
    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        const Vector3 position = effect->GetPosition();
        effect->Play(position);
    }
}

void StageDoor::Update(float realDeltaTime)
{
    if (!m_IsOpening) return;

    m_Elapsed = std::min(m_Elapsed + realDeltaTime, m_Definition.OpenSeconds);
    const bool isOpen = m_Elapsed >= m_Definition.OpenSeconds;
    Place(isOpen ? 1.0f : m_Elapsed / m_Definition.OpenSeconds, m_Elapsed);
    if (isOpen)
    {
        for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
        {
            effect->Stop();
        }
        m_IsOpening = false;
    }
}

void StageDoor::Finish()
{
    if (!m_IsOpening) return;

    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        effect->Stop();
        effect->ClearParticles();
    }
    Place(1.0f, m_Definition.OpenSeconds);
    m_IsOpening = false;
}

void StageDoor::Place(float progress, float openTime) const
{
    const std::shared_ptr<ObjectBase> door = m_Door.lock();
    if (!door || !door->IsActive() || door->IsDestroyRequested()) return;

    const float travel = progress * progress * (3.0f - 2.0f * progress);
    const float phase = DirectX::XM_2PI * m_Definition.ShakeFrequency * openTime;
    const float shake = std::sin(phase) * m_Definition.ShakeDistance * (1.0f - progress);
    Transform transform = m_ClosedTransform;
    Vector3 position = transform.GetPosition();
    position.y -= m_Definition.DropDistance * travel;
    position.z += shake;
    transform.SetPosition(position);
    door->SetTransform(transform);
}
