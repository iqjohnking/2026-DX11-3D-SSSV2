#pragma once

#include <cstddef>

#include <SimpleMath.h>

using ParticleEmitterId = std::size_t;
inline constexpr ParticleEmitterId kInvalidParticleEmitter = static_cast<ParticleEmitterId>(-1);

// 発射後の一粒の状態。生成設定は発射元ごとに共有する。
struct Particle
{
    DirectX::SimpleMath::Vector3 Position = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 Velocity = DirectX::SimpleMath::Vector3::Zero;
    float Age = 0.0f;
    // 地面追従の層で、地面から保つ高さ（発射時の spawnHeight）。
    float GroundOffset = 0.0f;
    float SpawnDelay = 0.0f;
    float LifeTime = 1.0f;
    float StartScale = 1.0f;
    float EndScale = 1.0f;
    DirectX::SimpleMath::Color StartColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f);
    DirectX::SimpleMath::Color EndColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 0.0f);
    float Rotation = 0.0f;
    float RotationSpeed = 0.0f;
    // 発射時の発射元の向き。Cross と Mesh の面・モデルの向きに使う。
    DirectX::SimpleMath::Quaternion Orientation = DirectX::SimpleMath::Quaternion::Identity;
    float FrameOffset = 0.0f;
    int AtlasFrame = 0;
    // randomAtlasRow の層で選んだ行。他の層では 0。
    int AtlasRow = 0;
    std::size_t TextureIndex = 0;
    ParticleEmitterId Emitter = kInvalidParticleEmitter;
};
