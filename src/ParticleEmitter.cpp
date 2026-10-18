#include "ParticleEmitter.h"

#include <utility>

ParticleEmitter::ParticleEmitter(std::shared_ptr<ParticleManager> manager) : m_Manager(std::move(manager))
{
}

bool ParticleEmitter::Initialize(const ParticleEffectData& data, std::string& error)
{
    Shutdown();
    error.clear();
    if (!m_Manager || data.Layers.empty())
    {
        error = "Particle manager and effect layers are required.";
        return false;
    }
    m_Layers.reserve(data.Layers.size());
    for (const ParticleEffectLayerData& layer : data.Layers)
    {
        const ParticleManager::EmitterId id = m_Manager->CreateEmitter(layer.Settings, error);
        if (id == ParticleManager::kInvalidEmitter)
        {
            Shutdown();
            return false;
        }
        m_Layers.push_back({id, layer.BurstCount});
        m_Manager->SetEmitterPosition(id, m_Position);
        m_Manager->SetEmissionEnabled(id, m_EmissionEnabled);
    }
    return true;
}

void ParticleEmitter::Shutdown()
{
    // 発射を止めても、発射済みの粒子は消さない。

    for (const ParticleEmitter::Layer& layer : m_Layers)
        m_Manager->UnregisterEmitter(layer.Id);
    m_Layers.clear();
}

void ParticleEmitter::Emit()
{
    for (const ParticleEmitter::Layer& layer : m_Layers)
    {
        m_Manager->SetEmitterPosition(layer.Id, m_Position);
        m_Manager->Emit(layer.Id, layer.BurstCount);
    }
}

void ParticleEmitter::EmitAt(const DirectX::SimpleMath::Vector3& position)
{
    SetPosition(position);
    Emit();
}

void ParticleEmitter::ClearParticles()
{
    for (const ParticleEmitter::Layer& layer : m_Layers)
        m_Manager->ClearEmitter(layer.Id);
}

std::size_t ParticleEmitter::GetAliveParticleCount() const
{
    std::size_t count = 0;
    for (const ParticleEmitter::Layer& layer : m_Layers)
        count += m_Manager->GetAliveParticleCount(layer.Id);
    return count;
}

void ParticleEmitter::SetPosition(const DirectX::SimpleMath::Vector3& position)
{
    m_Position = position;
    for (const ParticleEmitter::Layer& layer : m_Layers) m_Manager->SetEmitterPosition(layer.Id, position);
}

void ParticleEmitter::SetEmissionEnabled(bool enabled)
{
    m_EmissionEnabled = enabled;
    for (const ParticleEmitter::Layer& layer : m_Layers) m_Manager->SetEmissionEnabled(layer.Id, enabled);
}