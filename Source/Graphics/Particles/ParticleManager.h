#pragma once

#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>
#include "Graphics/Particles/Particle.h"
#include "Graphics/Particles/ParticleEmitterSettings.h"

class SpriteBillboard;
class Texture;

// 現在の世界の粒子を所有する。発射元やキャラクターへの参照は持たない。
class ParticleManager final
{
public:
    using EmitterId = ParticleEmitterId;
    static constexpr EmitterId kInvalidEmitter = kInvalidParticleEmitter;
    static std::shared_ptr<ParticleManager> GetInstance();
    ~ParticleManager();
    ParticleManager(const ParticleManager&) = delete;
    ParticleManager& operator=(const ParticleManager&) = delete;

    EmitterId CreateEmitter(const std::vector<std::string>& texturePaths, const ParticleEmitterSettings& settings, std::string& error);
    void UnregisterEmitter(EmitterId emitter);
    void SetEmitterPosition(EmitterId emitter, const DirectX::SimpleMath::Vector3& position);
    void SetEmitterAttachmentTransform(EmitterId emitter, const DirectX::SimpleMath::Matrix& localToWorld);
    void SetEmissionEnabled(EmitterId emitter, bool isEnabled);
    void Emit(EmitterId emitter, std::size_t count);
    void ClearEmitter(EmitterId emitter);
    // 場面切り替え時は発射元も無効にする。Id は再利用しない。
    void Clear();
    void Shutdown();
    void Update(float deltaTime);
    void Draw();
    std::size_t GetAliveParticleCount() const { return m_Particles.size(); }
    std::size_t GetAliveParticleCount(EmitterId emitter) const;
    std::size_t GetRegisteredEmitterCount() const;
    const std::vector<Particle>& GetParticles() const { return m_Particles; }

private:
    ParticleManager();
    struct Emitter
    {
        ParticleEmitterSettings Settings;
        std::vector<std::shared_ptr<const Texture>> Textures;
        DirectX::SimpleMath::Vector3 Position{};
        // 設定時は粒子をローカル座標で更新し、追従先の座標系で直交する二面に描く。
        std::optional<DirectX::SimpleMath::Matrix> AttachmentTransform;
        float SpawnAccumulator = 0.0f;
        std::size_t AliveCount = 0;
        bool IsRegistered = true;
        bool IsEmissionEnabled = false;
    };
    float RandomFloat(float minValue, float maxValue);
    int RandomInt(int minValue, int maxValue);
    DirectX::SimpleMath::Vector3 GenerateVelocity(const ParticleEmitterSettings& settings);
    void SpawnParticle(EmitterId emitter);
    bool IsValidEmitter(EmitterId emitter) const;
    // 発射元を破棄しても、粒子が消えるまで設定と画像を保持する。
    std::map<EmitterId, Emitter> m_Emitters;
    std::vector<Particle> m_Particles;
    EmitterId m_NextEmitter = 0;
    std::mt19937 m_Random{std::random_device{}()};
    std::unique_ptr<SpriteBillboard> m_Billboard;
};
