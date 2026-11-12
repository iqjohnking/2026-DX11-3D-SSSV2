#pragma once

#include <cstddef>

#include <SimpleMath.h>

enum class ParticleVelocityMode
{
    AxisRange,
    Sphere,
    Hemisphere,
};

enum class ParticleFacing
{
    Billboard,
    Cross,
};

// 素材や再生中の状態を含まない、粒子生成と表示の数値設定。
struct ParticleEmitterSettings
{
    ParticleFacing Facing = ParticleFacing::Billboard;
    ParticleVelocityMode VelocityDistribution = ParticleVelocityMode::AxisRange;
    DirectX::SimpleMath::Vector3 VelocityMin = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 VelocityMax = DirectX::SimpleMath::Vector3::Zero;
    float SpeedMin = 0.0f;
    float SpeedMax = 0.0f;
    float LifeTimeMin = 1.0f;
    float LifeTimeMax = 1.0f;
    float StartScaleMin = 1.0f;
    float StartScaleMax = 1.0f;
    float EndScaleMin = 1.0f;
    float EndScaleMax = 1.0f;
    DirectX::SimpleMath::Color StartColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f);
    DirectX::SimpleMath::Color EndColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 0.0f);
    float SpawnRadiusMin = 0.0f;
    float SpawnRadiusMax = 0.0f;
    float SpawnHeightMin = 0.0f;
    float SpawnHeightMax = 0.0f;
    float SpawnDelayMin = 0.0f;
    float SpawnDelayMax = 0.0f;
    float FadeInEnd = 0.0f;
    float FadeOutStart = 0.0f;
    float Gravity = 0.0f;
    float RotationMin = 0.0f;
    float RotationMax = 0.0f;
    float RotationSpeedMin = 0.0f;
    float RotationSpeedMax = 0.0f;
    int AtlasColumns = 1;
    int AtlasRows = 1;
    int AtlasFrameStart = 0;
    int AtlasPaddingPixels = 0;
    int FrameCount = 1;

    // 破片などは生成時に選んだコマを固定する。
    bool IsAtlasFrameRandom = false;
    float FrameOffsetMin = 0.0f;
    float FrameOffsetMax = 0.0f;

    // true は寿命に合わせて全画像・全コマを順番に再生する。
    bool IsTextureSequenceEnabled = false;
    float AnimationLoopSeconds = 0.0f;
    bool IsAdditive = false;
    bool IsFrameAspectRatioUsed = false;

    // 0 は手動発射だけ。連続発射は秒間隔で指定する。
    float SpawnInterval = 0.0f;
    int SpawnCountMin = 0;
    int SpawnCountMax = 0;
    std::size_t MaxParticles = 1024;
};
