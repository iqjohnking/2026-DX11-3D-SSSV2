#include "Graphics/Particles/ParticleEmitter.h"

#include <cmath>
#include <utility>

// ===== 準備 =====

ParticleEmitter::ParticleEmitter(std::shared_ptr<ParticleManager> manager) : m_Manager(std::move(manager))
{
}

bool ParticleEmitter::Initialize(const ParticleEffectData& data, std::string& error)
{
    error.clear();
    if (!m_Manager || data.Layers.empty())
    {
        error = "Particle manager and effect layers are required.";
        return false;
    }
    std::vector<Layer> nextLayers;
    nextLayers.reserve(data.Layers.size());
    for (const ParticleEffectLayerData& layer : data.Layers)
    {
        const ParticleManager::EmitterId id = m_Manager->CreateEmitter(layer, error);
        if (id == ParticleManager::kInvalidEmitter)
        {
            for (const Layer& created : nextLayers)
            {
                m_Manager->UnregisterEmitter(created.Id);
            }
            return false;
        }
        nextLayers.push_back({id});
        m_Manager->SetEmitterPosition(id, m_Position);
        m_Manager->SetEmitterRotation(id, m_Rotation);
        m_Manager->SetEmissionEnabled(id, m_IsEmissionEnabled);
    }
    // 全レイヤーの作成が成功してから、以前の発射元を置き換える。
    Shutdown();
    m_Layers = std::move(nextLayers);
    m_IsLooping = data.IsLooping;
    return true;
}

void ParticleEmitter::SetPosition(const DirectX::SimpleMath::Vector3& position)
{
    m_Position = position;
    if (!m_Manager) return;

    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->SetEmitterPosition(layer.Id, position);
    }
}

void ParticleEmitter::SetRotation(const DirectX::SimpleMath::Quaternion& rotation)
{
    m_Rotation = rotation;
    if (!m_Manager) return;

    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->SetEmitterRotation(layer.Id, rotation);
    }
}

void ParticleEmitter::SetDirection(const DirectX::SimpleMath::Vector3& direction)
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

void ParticleEmitter::SetAttachmentTransform(const DirectX::SimpleMath::Matrix& localToWorld)
{
    if (!m_Manager) return;

    for (const Layer& layer : m_Layers)
    {
        m_Manager->SetEmitterAttachmentTransform(layer.Id, localToWorld);
    }
}

void ParticleEmitter::SetVelocity(const DirectX::SimpleMath::Vector3& velocity)
{
    if (!m_Manager) return;

    for (const Layer& layer : m_Layers)
    {
        m_Manager->SetEmitterVelocity(layer.Id, velocity);
    }
}

void ParticleEmitter::SetEmissionEnabled(bool isEnabled)
{
    m_IsEmissionEnabled = isEnabled;
    if (!m_Manager) return;

    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->SetEmissionEnabled(layer.Id, isEnabled);
    }
}

// ===== 開始 =====

void ParticleEmitter::Play(const DirectX::SimpleMath::Vector3& position)
{
    EmitAt(position);
    if (m_IsLooping)
    {
        SetEmissionEnabled(true);
    }
}

// ===== 終了 =====

void ParticleEmitter::Shutdown()
{
    // 発射を止めても、発射済みの粒子は消さない。

    if (m_Manager)
    {
        for (const ParticleEmitter::Layer& layer : m_Layers)
        {
            m_Manager->UnregisterEmitter(layer.Id);
        }
    }
    m_Layers.clear();
}

void ParticleEmitter::ClearParticles()
{
    if (!m_Manager) return;

    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->ClearEmitter(layer.Id);
    }
}

// ===== 細部 =====

void ParticleEmitter::Emit()
{
    if (!m_Manager) return;

    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->EmitBurst(layer.Id);
    }
}

void ParticleEmitter::EmitAt(const DirectX::SimpleMath::Vector3& position)
{
    SetPosition(position);
    Emit();
}

std::size_t ParticleEmitter::GetAliveParticleCount() const
{
    if (!m_Manager) return 0;

    std::size_t count = 0;
    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        count += m_Manager->GetAliveParticleCount(layer.Id);
    }
    return count;
}
