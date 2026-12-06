#pragma once

#include <cstddef>

#include <SimpleMath.h>

// 発射後の一粒の状態。粒子は発射元が持ち、生成設定はその発射元の粒子で共有する。
struct Particle
{
    DirectX::SimpleMath::Vector3 Position = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 Velocity = DirectX::SimpleMath::Vector3::Zero;
    float Age = 0.0f;
    // 地面追従の発射元で、地面から保つ高さ（発射時の spawnHeight）。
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
    // randomAtlasRow の発射元で選んだ行。他の発射元では 0。
    int AtlasRow = 0;
    std::size_t TextureIndex = 0;
};
