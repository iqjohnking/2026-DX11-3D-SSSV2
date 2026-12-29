#include "Object/Terrain/StageDoor.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Particles/ParticleEffectLoader.h"

using DirectX::SimpleMath::Matrix;
using DirectX::SimpleMath::Quaternion;
using DirectX::SimpleMath::Vector3;

namespace
{
    // 煙の効果はローカル -Z を扉の外側として作ってある。煙の位置に最も近い側面の外側へ -Z を向ける。
    Quaternion GetSmokeRotation(const Vector3& smokePosition, const Matrix& doorWorld, float width, float depth)
    {
        const Vector3 local = Vector3::Transform(smokePosition, doorWorld.Invert());
        const bool isSideX = std::abs(local.x) / width > std::abs(local.z) / depth;
        const Vector3 localOutward = isSideX ? Vector3(local.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f) : Vector3(0.0f, 0.0f, local.z > 0.0f ? 1.0f : -1.0f);
        const Vector3 outward = Vector3::TransformNormal(localOutward, doorWorld);
        return Quaternion::CreateFromYawPitchRoll(std::atan2(-outward.x, -outward.z), 0.0f, 0.0f);
    }
}

bool StageDoor::PreloadResources(const StageDoorDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    if (definition.SmokeEffect.empty()) return true;
    if (!ParticleEffectLoader::Preload(definition.SmokeEffect, cancelled, error))
    {
        error = "smokeEffect: " + error;
        return false;
    }
    return true;
}

bool StageDoor::InitializeDoor(const StageDoorDefinition& definition, const Transform& closedTransform, std::string& error)
{
    m_Definition = definition;
    m_ClosedTransform = closedTransform;
    if (m_Definition.StartsOpen)
    {
        m_State = State::Open;
        m_Elapsed = m_Definition.OpenSeconds;
    }
    if (m_Definition.SmokeEffect.empty()) return true;

    ParticleEffectData data;
    if (!ParticleEffectLoader::Load(m_Definition.SmokeEffect, data, error))
    {
        error = "smokeEffect: " + error;
        return false;
    }
    if (!data.IsLooping)
    {
        error = "smokeEffect must name a looping effect.";
        return false;
    }
    std::vector<std::unique_ptr<ParticleEffect>> effects;
    for (const Vector3& position : m_Definition.SmokePositions)
    {
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
        if (!effect->Initialize(data, error))
        {
            error = "smokeEffect: " + error;
            return false;
        }
        effect->SetPosition(position);
        effect->SetRotation(GetSmokeRotation(position, closedTransform.GetMatrix(), GetWidth(), GetDepth()));
        effects.push_back(std::move(effect));
    }
    m_SmokeEffects = std::move(effects);
    return true;
}

void StageDoor::Open()
{
    if (m_State == State::Closed || m_State == State::Closing) StartMovement(State::Opening);
}

void StageDoor::Close()
{
    if (m_State == State::Open || m_State == State::Opening) StartMovement(State::Closing);
}

void StageDoor::StartMovement(State state)
{
    if (!IsActive()) return;

    m_State = state;
    // 煙の発射元は床の継ぎ目に固定し、扉が沈んでも一緒に下げない。
    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        effect->Play(effect->GetPosition());
    }
}

void StageDoor::UpdateMovement(float deltaTime)
{
    if (!IsMoving() || !IsActive()) return;

    const bool isOpening = m_State == State::Opening;
    m_Elapsed = std::clamp(m_Elapsed + (isOpening ? deltaTime : -deltaTime), 0.0f, m_Definition.OpenSeconds);
    Place(m_Elapsed / m_Definition.OpenSeconds);
    if (m_Elapsed == (isOpening ? m_Definition.OpenSeconds : 0.0f))
    {
        for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
        {
            effect->Stop();
        }
        m_State = isOpening ? State::Open : State::Closed;
    }
}

void StageDoor::FinishMovement()
{
    if (!IsMoving()) return;

    for (const std::unique_ptr<ParticleEffect>& effect : m_SmokeEffects)
    {
        effect->Stop();
        effect->ClearParticles();
    }
    const bool isOpening = m_State == State::Opening;
    m_Elapsed = isOpening ? m_Definition.OpenSeconds : 0.0f;
    Place(isOpening ? 1.0f : 0.0f);
    m_State = isOpening ? State::Open : State::Closed;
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
void StageDoor::InheritMovement(const StageDoor& previous)
{
    const bool isPreviousOpen = previous.m_State == State::Open || previous.m_State == State::Opening;
    if (isPreviousOpen == previous.m_Definition.StartsOpen) return;

    if (isPreviousOpen)
    {
        Open();
    }
    else
    {
        Close();
    }
    FinishMovement();
}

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
    // 扉の向きに関わらず、薄い側の軸に沿って前後に揺らす。
    const Vector3 localAxis = (GetWidth() < GetDepth()) ? Vector3::UnitX : Vector3::UnitZ;
    Vector3 shakeAxis = Vector3::TransformNormal(localAxis, closedTransform.GetMatrix());
    shakeAxis.Normalize();
    position += shakeAxis * shake;
    transform.SetPosition(position);
    return transform;
}
