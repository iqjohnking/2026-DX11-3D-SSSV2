#include "ParticleEffectPresets.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Vector3;

namespace
{

    constexpr int kAtlasPaddingPixels = 8;
    constexpr int kDebrisSparkAtlasColumns = 5;
    constexpr int kSparkAtlasFrame = 4;
    constexpr int kDebrisAtlasFrameCount = 4;
    constexpr int kExplosionAtlasColumns = 6;
    constexpr int kExplosionAtlasRows = 5;
    constexpr int kExplosionAtlasFrameCount = 30;

    ParticleEmitterSettings MakeSparkSettings()
    {
        ParticleEmitterSettings settings;
        settings.TexturePaths = { "assets/texture/particle/debris_spark_sheet.png" };
        settings.AtlasColumns = kDebrisSparkAtlasColumns;
        settings.AtlasFrameStart = kSparkAtlasFrame;
        settings.AtlasPaddingPixels = kAtlasPaddingPixels;
        settings.VelocityDistribution = ParticleVelocityMode::Sphere;
        settings.SpeedMin = 2.5f;
        settings.SpeedMax = 7.0f;
        settings.LifeTimeMin = 0.35f;
        settings.LifeTimeMax = 0.7f;
        settings.StartScaleMin = 0.06f;
        settings.StartScaleMax = 0.10f;
        settings.EndScaleMin = 0.015f;
        settings.EndScaleMax = 0.03f;
        settings.StartColor = Color(1.0f, 0.72f, 0.20f, 0.95f);
        settings.EndColor = Color(0.90f, 0.12f, 0.02f, 0.0f);
        settings.Gravity = 4.0f;
        settings.RotationMin = -3.1415926535f;
        settings.RotationMax = 3.1415926535f;
        settings.RotationSpeedMin = -5.0f;
        settings.RotationSpeedMax = 5.0f;
        settings.MaxParticles = 128;
        return settings;
    }

    ParticleEmitterSettings MakeFireSettings()
    {
        ParticleEmitterSettings settings;
        settings.TexturePaths = { "assets/texture/particle/explosion_sheet.png" };
        settings.AtlasColumns = kExplosionAtlasColumns;
        settings.AtlasRows = kExplosionAtlasRows;
        settings.AtlasPaddingPixels = kAtlasPaddingPixels;
        settings.FrameCount = kExplosionAtlasFrameCount;
        settings.VelocityDistribution = ParticleVelocityMode::AxisRange;
        settings.VelocityMin = Vector3(-0.18f, -0.18f, -0.18f);
        settings.VelocityMax = Vector3(0.18f, 0.18f, 0.18f);
        settings.LifeTimeMin = 0.8f;
        settings.LifeTimeMax = 1.0f;
        settings.StartScaleMin = 1.8f;
        settings.StartScaleMax = 2.4f;
        settings.EndScaleMin = 2.4f;
        settings.EndScaleMax = 3.2f;
        settings.StartColor = Color(1.0f, 0.90f, 0.70f, 0.9f);
        settings.EndColor = Color(1.0f, 0.25f, 0.02f, 0.0f);
        settings.RotationMin = -3.1415926535f;
        settings.RotationMax = 3.1415926535f;
        settings.RotationSpeedMin = -1.0f;
        settings.RotationSpeedMax = 1.0f;
        settings.TextureSequence = true;
        settings.MaxParticles = 8;
        return settings;
    }

    ParticleEmitterSettings MakeSmokeSettings()
    {
        ParticleEmitterSettings settings;
        settings.TexturePaths = { "assets/texture/particle/smoke_sheet.png" };
        settings.VelocityDistribution = ParticleVelocityMode::AxisRange;
        settings.VelocityMin = Vector3(-0.75f, 0.55f, -0.75f);
        settings.VelocityMax = Vector3(0.75f, 1.35f, 0.75f);
        settings.LifeTimeMin = 1.8f;
        settings.LifeTimeMax = 2.8f;
        settings.StartScaleMin = 1.0f;
        settings.StartScaleMax = 1.7f;
        settings.EndScaleMin = 3.2f;
        settings.EndScaleMax = 5.2f;
        settings.StartColor = Color(0.32f, 0.32f, 0.32f, 0.65f);
        settings.EndColor = Color(0.16f, 0.16f, 0.16f, 0.0f);
        settings.Gravity = -0.09f;
        settings.RotationMin = -3.1415926535f;
        settings.RotationMax = 3.1415926535f;
        settings.RotationSpeedMin = -0.45f;
        settings.RotationSpeedMax = 0.45f;
        settings.AtlasColumns = 5;
        settings.AtlasRows = 5;
        settings.FrameCount = 21;
        settings.FrameOffsetMin = 0.0f;
        settings.FrameOffsetMax = 3.0f;
        settings.MaxParticles = 64;
        return settings;
    }

    ParticleEmitterSettings MakeDebrisSettings()
    {
        ParticleEmitterSettings settings;
        settings.TexturePaths = { "assets/texture/particle/debris_spark_sheet.png" };
        settings.AtlasColumns = kDebrisSparkAtlasColumns;
        settings.AtlasPaddingPixels = kAtlasPaddingPixels;
        settings.FrameCount = kDebrisAtlasFrameCount;
        settings.RandomAtlasFrame = true;
        settings.VelocityDistribution = ParticleVelocityMode::Sphere;
        settings.SpeedMin = 8.0f;
        settings.SpeedMax = 14.0f;
        settings.LifeTimeMin = 0.9f;
        settings.LifeTimeMax = 1.3f;
        settings.StartScaleMin = 1.0f;
        settings.StartScaleMax = 2.0f;
        settings.EndScaleMin = 0.04f;
        settings.EndScaleMax = 0.10f;
        settings.StartColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
        settings.EndColor = Color(0.2f, 0.2f, 0.2f, 0.25f);
        settings.Gravity = 9.8f;
        settings.RotationMin = -3.1415926535f;
        settings.RotationMax = 3.1415926535f;
        settings.RotationSpeedMin = -3.5f;
        settings.RotationSpeedMax = 3.5f;
        settings.MaxParticles = 96;
        return settings;
    }
}

namespace ParticleEffectPresets
{
    const ParticleEffectData& Sparks()
    {
        static const ParticleEffectData data{ { { MakeSparkSettings(), 24 } } };
        return data;
    }

    const ParticleEffectData& Fire()
    {
        static const ParticleEffectData data{ { { MakeFireSettings(), 3 } } };
        return data;
    }

    const ParticleEffectData& Smoke()
    {
        static const ParticleEffectData data{ { { MakeSmokeSettings(), 15 } } };
        return data;
    }

    const ParticleEffectData& Debris()
    {
        static const ParticleEffectData data{ { { MakeDebrisSettings(), 30 } } };
        return data;
    }

    const ParticleEffectData& RobotExplosion()
    {

        static const ParticleEffectData data{ {
            Sparks().Layers.front(), Fire().Layers.front(),
            Smoke().Layers.front(), Debris().Layers.front() } };
        return data;
    }
}
