#pragma once

#include <memory>
#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEffectData.h"
#include "Graphics/Particles/ParticleManager.h"

// 一つのエフェクト（複数の発射元の組）への発射要求だけを管理する。発射元と粒子は Manager が所有する。
class ParticleEffect final
{
public:
    explicit ParticleEffect(std::shared_ptr<ParticleManager> manager);
    ~ParticleEffect() { Shutdown(); }
    ParticleEffect(const ParticleEffect&) = delete;
    ParticleEffect& operator=(const ParticleEffect&) = delete;
    bool Initialize(const ParticleEffectData& data, std::string& error);
    void Shutdown();
    void Emit();
    void EmitAt(const DirectX::SimpleMath::Vector3& position);
    // 開始時の発射を行い、循環エフェクトなら Stop まで連続発射を続ける。
    void Play(const DirectX::SimpleMath::Vector3& position);
    // 連続発射だけを止める。発射済みの粒子は寿命まで残る。
    void Stop() { SetEmissionEnabled(false); }
    bool IsLooping() const { return m_IsLooping; }
    void ClearParticles();
    void SetPosition(const DirectX::SimpleMath::Vector3& position);
    // 以後に発射する粒子の出現範囲・初速度・面とモデルの向き。発射済みの粒子は変えない。
    void SetRotation(const DirectX::SimpleMath::Quaternion& rotation);
    // 局所 +X（速度と板の長手）を direction へ向ける回転を設定する。direction は正規化済みであること。
    void SetDirection(const DirectX::SimpleMath::Vector3& direction);
    // 初期化後、発射前に設定する。発射済みの粒子も、この行列の位置と向きに追従する。
    void SetAttachmentTransform(const DirectX::SimpleMath::Matrix& localToWorld);
    // 以後に発射する粒子へ、各発射元の inheritVelocity の割合で足す世界速度。
    void SetVelocity(const DirectX::SimpleMath::Vector3& velocity);
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    void SetEmissionEnabled(bool isEnabled);
    bool IsEmissionEnabled() const { return m_IsEmissionEnabled; }
    bool IsInitialized() const { return !m_EmitterIds.empty(); }
    bool IsPlaying() const { return GetAliveParticleCount() > 0; }
    std::size_t GetAliveParticleCount() const;
private:
    std::shared_ptr<ParticleManager> m_Manager;
    // このエフェクトの発射元。一回の発射数（burstCount）などは再読込に追従するよう Manager 側が持つ。
    std::vector<ParticleManager::EmitterId> m_EmitterIds;
    DirectX::SimpleMath::Vector3 m_Position{};
    DirectX::SimpleMath::Quaternion m_Rotation = DirectX::SimpleMath::Quaternion::Identity;
    // 連続発射は Play で明示的に始める。作成しただけでは発射しない。
    bool m_IsEmissionEnabled = false;
    bool m_IsLooping = false;
};
