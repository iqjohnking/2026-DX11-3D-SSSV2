#include "Object/Terrain/StageDoor.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Particles/ParticleEffectLoader.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    std::string SmokeContext(const SceneObjectDefinition& definition)
    {
        return "Object " + definition.Id + ".properties.door.smokeEffect";
    }
}

bool StageDoor::PreloadResources(const SceneObjectDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    if (definition.Door->SmokeEffect.empty()) return true;
    if (!ParticleEffectLoader::Preload(definition.Door->SmokeEffect, cancelled, error))
    {
        error = SmokeContext(definition) + ": " + error;
        return false;
    }
    return true;
}

bool StageDoor::InitializeDoor(const SceneObjectDefinition& definition, std::string& error)
{
    m_Definition = *definition.Door;
    m_ClosedTransform = definition.InitialTransform;
    if (m_Definition.SmokeEffect.empty()) return true;

    ParticleEffectData data;
    if (!ParticleEffectLoader::Load(m_Definition.SmokeEffect, data, error))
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
    for (const Vector3& position : m_Definition.SmokePositions)
    {
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
        if (!effect->Initialize(data, error))
        {
            error = SmokeContext(definition) + ": " + error;
            return false;
        }
        effect->SetPosition(position);
        effects.push_back(std::move(effect));
    }
    m_SmokeEffects = std::move(effects);
    return true;
}

void StageDoor::Open()
{
    if (m_State != State::Closed || !IsActive()) return;

    m_State = State::Opening;
    // 煙の発射元は床の継ぎ目に固定し、扉が沈んでも一緒に下げない。
    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        effect->Play(effect->GetPosition());
    }
}

void StageDoor::UpdateOpening(float deltaTime)
{
    if (m_State != State::Opening || !IsActive()) return;

    m_Elapsed = std::min(m_Elapsed + deltaTime, m_Definition.OpenSeconds);
    Place(m_Elapsed / m_Definition.OpenSeconds);
    if (m_Elapsed >= m_Definition.OpenSeconds)
    {
        for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
        {
            effect->Stop();
        }
        m_State = State::Open;
    }
}

void StageDoor::FinishOpening()
{
    if (m_State == State::Open) return;

    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        effect->Stop();
        effect->ClearParticles();
    }
    m_Elapsed = m_Definition.OpenSeconds;
    Place(1.0f);
    m_State = State::Open;
}

void StageDoor::SetClosedTransform(const Transform& transform)
{
    m_ClosedTransform = transform;
    Place(m_Elapsed / m_Definition.OpenSeconds);
}

void StageDoor::OnTransformParentChanged(const Transform& oldParentWorld, const Transform& newParentWorld)
{
    const Transform closedWorld = Transform::Compose(m_ClosedTransform, oldParentWorld);
    m_ClosedTransform = Transform::RelativeTo(closedWorld, newParentWorld);
}

#if defined(_DEBUG)
Transform StageDoor::GetEditedLocalTransform(const Transform& closedTransform) const
{
    return GetOpeningTransform(closedTransform, m_Elapsed / m_Definition.OpenSeconds);
}
#endif

void StageDoor::Place(float progress)
{
    SetLocalTransform(GetOpeningTransform(m_ClosedTransform, progress));
}

Transform StageDoor::GetOpeningTransform(const Transform& closedTransform, float progress) const
{
    const float travel = progress * progress * (3.0f - 2.0f * progress);
    const float phase = DirectX::XM_2PI * m_Definition.ShakeFrequency * m_Elapsed;
    const float shake = std::sin(phase) * m_Definition.ShakeDistance * (1.0f - progress);
    Transform transform = closedTransform;
    Vector3 position = transform.GetPosition();
    position.y -= m_Definition.DropDistance * travel;
    position.z += shake;
    transform.SetPosition(position);
    return transform;
}
