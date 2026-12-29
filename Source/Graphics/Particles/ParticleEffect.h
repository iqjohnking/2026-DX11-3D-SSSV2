#pragma once

#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEffectData.h"
#include "Graphics/Particles/ParticleManager.h"

/// 一つのエフェクト（複数の発射元の組）への発射要求だけを管理する。発射元と粒子は Manager が所有する。
class ParticleEffect final
{
public:
    ParticleEffect() = default;
    ~ParticleEffect() { Shutdown(); }
    ParticleEffect(const ParticleEffect&) = delete;
    ParticleEffect& operator=(const ParticleEffect&) = delete;
    bool Initialize(const ParticleEffectData& data, std::string& error);
    void Shutdown();
    void Emit();
    void EmitAt(const DirectX::SimpleMath::Vector3& position);
    /// 開始時に一度発射する。循環エフェクトなら、その後の連続発射も有効にする。
    void Play(const DirectX::SimpleMath::Vector3& position);
    void Play(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Quaternion& rotation);
    /// 連続発射だけを止める。発射済みの粒子は寿命まで残る。
    void Stop() { SetEmissionEnabled(false); }
    bool IsLooping() const;
    void ClearParticles();
    void SetPosition(const DirectX::SimpleMath::Vector3& position);
    /// 以後に発射する粒子の出現範囲・初速度・面とモデルの向き。発射済みの粒子は変えない。
    void SetRotation(const DirectX::SimpleMath::Quaternion& rotation);
    /// 局所 +X（速度と板の長手）を direction へ向ける回転を設定する。direction は正規化済みであること。
    void SetDirection(const DirectX::SimpleMath::Vector3& direction);
    /// 武器の長手を局所 +X に合わせ、縮尺を除いた姿勢を渡す。発射済みの粒子も追従する。
    void SetAttachmentTransform(const DirectX::SimpleMath::Matrix& localToWorld);
    /// 以後に発射する粒子の初速度へ inheritVelocity の割合で足す。追従先があればそのローカル座標、なければワールド座標の速度。
    void SetVelocity(const DirectX::SimpleMath::Vector3& velocity);
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    void SetEmissionEnabled(bool isEnabled);
    bool IsEmissionEnabled() const { return m_IsEmissionEnabled; }
    bool IsInitialized() const { return !m_EmitterIds.empty(); }
    bool IsPlaying() const { return GetAliveParticleCount() > 0; }
    std::size_t GetAliveParticleCount() const;
private:
    // このエフェクトの発射元。一回の発射数（burstCount）などは再読込に追従するよう Manager 側が持つ。
    std::vector<ParticleManager::EmitterId> m_EmitterIds;
    DirectX::SimpleMath::Vector3 m_Position{};
    DirectX::SimpleMath::Quaternion m_Rotation = DirectX::SimpleMath::Quaternion::Identity;
    // 連続発射は Play で明示的に始める。作成しただけでは発射しない。
    bool m_IsEmissionEnabled = false;
};
