#include "Graphics/Particles/ParticleEffect.h"

#include <cmath>
#include <utility>

// ===== 準備 =====

ParticleEffect::ParticleEffect(std::shared_ptr<ParticleManager> manager) : m_Manager(std::move(manager))
{
}

bool ParticleEffect::Initialize(const ParticleEffectData& data, std::string& error)
{
    error.clear();
    if (!m_Manager || data.Emitters.empty())
    {
        error = "Particle manager and effect emitters are required.";
        return false;
    }
    std::vector<ParticleManager::EmitterId> nextIds;
    nextIds.reserve(data.Emitters.size());
    for (const ParticleEmitterData& emitter : data.Emitters)
    {
        const ParticleManager::EmitterId id = m_Manager->CreateEmitter(emitter, error);
        if (id == ParticleManager::kInvalidEmitter)
        {
            for (const ParticleManager::EmitterId created : nextIds)
            {
                m_Manager->UnregisterEmitter(created);
            }
            return false;
        }
        nextIds.push_back(id);
        m_Manager->SetEmitterPosition(id, m_Position);
        m_Manager->SetEmitterRotation(id, m_Rotation);
        m_Manager->SetEmissionEnabled(id, m_IsEmissionEnabled);
    }
    // 全発射元の作成が成功してから、以前の発射元を置き換える。
    Shutdown();
    m_EmitterIds = std::move(nextIds);
    m_IsLooping = data.IsLooping;
    return true;
}

void ParticleEffect::SetPosition(const DirectX::SimpleMath::Vector3& position)
{
    m_Position = position;
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->SetEmitterPosition(id, position);
    }
}

void ParticleEffect::SetRotation(const DirectX::SimpleMath::Quaternion& rotation)
{
    m_Rotation = rotation;
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->SetEmitterRotation(id, rotation);
    }
}

void ParticleEffect::SetDirection(const DirectX::SimpleMath::Vector3& direction)
{
    using DirectX::SimpleMath::Vector3;
    const Vector3 up = (std::abs(direction.y) > 0.99f) ? Vector3::UnitZ : Vector3::Up;
    Vector3 backward = direction.Cross(up);
    backward.Normalize();
    const Vector3 directionUp = backward.Cross(direction);
    DirectX::SimpleMath::Matrix basis = DirectX::SimpleMath::Matrix::Identity;
    basis.Right(direction);
    basis.Up(directionUp);
    basis.Backward(backward);
    SetRotation(DirectX::SimpleMath::Quaternion::CreateFromRotationMatrix(basis));
}

void ParticleEffect::SetAttachmentTransform(const DirectX::SimpleMath::Matrix& localToWorld)
{
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->SetEmitterAttachmentTransform(id, localToWorld);
    }
}

void ParticleEffect::SetVelocity(const DirectX::SimpleMath::Vector3& velocity)
{
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->SetEmitterVelocity(id, velocity);
    }
}

void ParticleEffect::SetEmissionEnabled(bool isEnabled)
{
    m_IsEmissionEnabled = isEnabled;
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->SetEmissionEnabled(id, isEnabled);
    }
}

// ===== 開始 =====

void ParticleEffect::Play(const DirectX::SimpleMath::Vector3& position)
{
    EmitAt(position);
    if (m_IsLooping)
    {
        SetEmissionEnabled(true);
    }
}

// ===== 終了 =====

void ParticleEffect::Shutdown()
{
    // 発射を止めても、発射済みの粒子は消さない。

    if (m_Manager)
    {
        for (const ParticleManager::EmitterId id : m_EmitterIds)
        {
            m_Manager->UnregisterEmitter(id);
        }
    }
    m_EmitterIds.clear();
}

void ParticleEffect::ClearParticles()
{
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->ClearEmitter(id);
    }
}

// ===== 細部 =====

void ParticleEffect::Emit()
{
    if (!m_Manager) return;

    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        m_Manager->EmitBurst(id);
    }
}

void ParticleEffect::EmitAt(const DirectX::SimpleMath::Vector3& position)
{
    SetPosition(position);
    Emit();
}

std::size_t ParticleEffect::GetAliveParticleCount() const
{
    if (!m_Manager) return 0;

    std::size_t count = 0;
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        count += m_Manager->GetAliveParticleCount(id);
    }
    return count;
}
