#include "Graphics/Particles/ParticleEffect.h"

#include <cmath>
#include <memory>
#include <utility>

// ===== 準備 =====

bool ParticleEffect::Initialize(const ParticleEffectData& data, std::string& error)
{
    error.clear();
    if (data.Emitters.empty())
    {
        error = "Effect emitters are required.";
        return false;
    }
    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    std::vector<ParticleManager::EmitterId> nextIds;
    nextIds.reserve(data.Emitters.size());
    for (const ParticleEmitterData& emitter : data.Emitters)
    {
        const ParticleManager::EmitterId id = manager->CreateEmitter(emitter, error);
        if (id == ParticleManager::kInvalidEmitter)
        {
            for (const ParticleManager::EmitterId created : nextIds)
            {
                manager->UnregisterEmitter(created);
            }
            return false;
        }
        nextIds.push_back(id);
#if defined(_DEBUG)
        manager->SetEmitterDebugEffectName(id, data.DebugEffectName);
#endif
        manager->SetEmitterPosition(id, m_Position);
        manager->SetEmitterRotation(id, m_Rotation);
        manager->SetEmissionEnabled(id, m_IsEmissionEnabled);
    }
    // 全発射元の作成が成功してから、以前の発射元を置き換える。
    Shutdown();
    m_EmitterIds = std::move(nextIds);
    return true;
}

void ParticleEffect::SetPosition(const DirectX::SimpleMath::Vector3& position)
{
    m_Position = position;
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->SetEmitterPosition(id, position);
    }
}

void ParticleEffect::SetRotation(const DirectX::SimpleMath::Quaternion& rotation)
{
    m_Rotation = rotation;
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->SetEmitterRotation(id, rotation);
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
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->SetEmitterAttachmentTransform(id, localToWorld);
    }
}

void ParticleEffect::SetVelocity(const DirectX::SimpleMath::Vector3& velocity)
{
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->SetEmitterVelocity(id, velocity);
    }
}

void ParticleEffect::SetEmissionEnabled(bool isEnabled)
{
    m_IsEmissionEnabled = isEnabled;
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->SetEmissionEnabled(id, isEnabled);
    }
}

// ===== 開始 =====

void ParticleEffect::Play(const DirectX::SimpleMath::Vector3& position)
{
    EmitAt(position);
    SetEmissionEnabled(IsLooping());
}

void ParticleEffect::Play(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Quaternion& rotation)
{
    SetRotation(rotation);
    Play(position);
}

bool ParticleEffect::IsLooping() const
{
    // 編集で発射方法が変わるので、初期化時の値を保持しない。
    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        if (manager->HasContinuousEmission(id)) return true;
    }
    return false;
}

// ===== 終了 =====

void ParticleEffect::Shutdown()
{
    // 発射を止めても、発射済みの粒子は消さない。

    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->UnregisterEmitter(id);
    }
    m_EmitterIds.clear();
}

void ParticleEffect::ClearParticles()
{
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->ClearEmitter(id);
    }
}

// ===== 細部 =====

void ParticleEffect::Emit()
{
    if (m_EmitterIds.empty()) return;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        manager->EmitBurst(id);
    }
}

void ParticleEffect::EmitAt(const DirectX::SimpleMath::Vector3& position)
{
    SetPosition(position);
    Emit();
}

std::size_t ParticleEffect::GetAliveParticleCount() const
{
    if (m_EmitterIds.empty()) return 0;

    const std::shared_ptr<ParticleManager> manager = ParticleManager::GetInstance();
    std::size_t count = 0;
    for (const ParticleManager::EmitterId id : m_EmitterIds)
    {
        count += manager->GetAliveParticleCount(id);
    }
    return count;
}
