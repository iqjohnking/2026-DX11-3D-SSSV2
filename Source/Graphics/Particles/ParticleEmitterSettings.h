#pragma once

#include <cstddef>

#include <SimpleMath.h>

/// 出現範囲の高さを取るローカル軸。初速度や板の向きには影響しない。
enum class ParticleSpawnAxis { X, Y, Z };

/// 初速を軸ごとの範囲または球内の方向から抽選する。
enum class ParticleVelocityMode
{
    AxisRange,
    Sphere,
};

/// 板の向き、複数面の組み合わせ、モデル描画を選ぶ。
enum class ParticleFacing
{
    /// カメラの平面に平行な板。
    CameraPlane,
    Cross,
    /// 移動方向へ伸ばした板。面はカメラへ向ける。速度で向きを決められないときはカメラの位置へ向ける。
    Velocity,
    // 低モデルを発射時の向きで描く。モデルは発射元の mesh で指定する。
    Mesh,
    // 画面に平行な板を、発射方向が画面に映る角度に合わせる。
    Directional,
    // 世界の水平面に寝かせた板。長手は水平方向の速度（ほぼ 0 なら発射時の向きの局部 +X）。カメラへは向けない。
    Ground,
    // ローカル XY・XZ・YZ 平面に板を1枚ずつ置く。
    TriPlane,
};

/// 画像の再生方法。Random は生成時に選んだコマを固定する。
enum class ParticleTextureMode
{
    Static,
    Random,
    Once,
    Loop,
    Scroll,
};

/// 寿命の進度 0～1 を変化の進度へ変える曲線。
enum class ParticleCurve
{
    Linear,
    EaseIn,
    EaseOut,
    SmoothStep,
};

/// 素材や再生中の状態を含まない、粒子生成と表示の数値設定。
struct ParticleEmitterSettings
{
    // ----- 発射 -----
    // 極端に短い間隔は、更新時に連続発射として扱わない。
    static constexpr float kSpawnIntervalThreshold = 0.0001f;
    bool HasContinuousEmission() const { return SpawnInterval > kSpawnIntervalThreshold && SpawnCountMax > 0; }

    // 0 は手動発射だけ。連続発射は秒間隔で指定する。
    float SpawnInterval = 0.0f;
    int SpawnCountMin = 0;
    int SpawnCountMax = 0;
    float LifeTimeMin = 1.0f;
    float LifeTimeMax = 1.0f;
    float SpawnDelayMin = 0.0f;
    float SpawnDelayMax = 0.0f;
    ParticleSpawnAxis SpawnAxis = ParticleSpawnAxis::Y;
    float SpawnRadiusMin = 0.0f;
    float SpawnRadiusMax = 0.0f;
    float SpawnHeightMin = 0.0f;
    float SpawnHeightMax = 0.0f;
    std::size_t MaxParticles = 1024;

    // ----- 形状 -----
    ParticleFacing Facing = ParticleFacing::CameraPlane;
    // 直交する3枚の板をまとめて回す角度。
    DirectX::SimpleMath::Vector3 TriPlaneRotationDegrees = DirectX::SimpleMath::Vector3::Zero;

    // ----- 移動 -----
    ParticleVelocityMode VelocityDistribution = ParticleVelocityMode::AxisRange;
    DirectX::SimpleMath::Vector3 VelocityMin = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 VelocityMax = DirectX::SimpleMath::Vector3::Zero;
    float SpeedMin = 0.0f;
    float SpeedMax = 0.0f;
    float Gravity = 0.0f;
    // 速度の減衰（1/秒）。毎秒 exp(-Drag) 倍になる。0 は減衰しない。
    float Drag = 0.0f;
    // 発射後この秒数の間、発射元の移動に合わせて粒子も動かす。0 は発射位置に残す。追従先を持つ発射元では使わない。
    float FollowSeconds = 0.0f;
    // 発射時に、発射元へ与えられた速度（命中した相手のノックバックなど）を初速へ足す割合。0 は足さない。
    float InheritVelocity = 0.0f;
    // true は毎フレーム、地面の高さ + 発射時の spawnHeight へ高さを合わせる（ParticleManager に地面の問い合わせがある時だけ）。
    // 追従先を持つ発射元では使わない。
    bool IsGroundFollowEnabled = false;

    // ----- 大きさと回転 -----
    float StartScaleMin = 1.0f;
    float StartScaleMax = 1.0f;
    float EndScaleMin = 1.0f;
    float EndScaleMax = 1.0f;
    ParticleCurve ScaleCurve = ParticleCurve::Linear;
    // 大きさに掛ける軸ごとの倍率。板は x が横・y が縦、Mesh は xyz。
    DirectX::SimpleMath::Vector3 StartScaleAxes = DirectX::SimpleMath::Vector3::One;
    DirectX::SimpleMath::Vector3 EndScaleAxes = DirectX::SimpleMath::Vector3::One;
    bool IsFrameAspectRatioUsed = false;
    // Velocity と Ground の板で、速さ 1（単位/秒）あたりに足す長さ。
    float VelocityStretch = 0.0f;
    float RotationMin = 0.0f;
    float RotationMax = 0.0f;
    float RotationSpeedMin = 0.0f;
    float RotationSpeedMax = 0.0f;

    // ----- 画像 -----
    int AtlasColumns = 1;
    int AtlasRows = 1;
    int AtlasFrameStart = 0;
    int FrameCount = 1;
    int AtlasPaddingPixels = 0;
    ParticleTextureMode TextureMode = ParticleTextureMode::Static;
    bool PlaysAtlasFrames() const { return TextureMode == ParticleTextureMode::Once || TextureMode == ParticleTextureMode::Loop; }
    // 粒子ごとにアトラスの行を一つ選び、その行の中でコマを再生する（行＝見た目の種類、列＝時間）。
    // atlasFrameStart 0、frameCount は atlasColumns 以下で使う。
    bool IsAtlasRowRandom = false;
    float FrameOffsetMin = 0.0f;
    float FrameOffsetMax = 0.0f;
    float AnimationLoopSeconds = 0.0f;
    // 画像の流れる速さ（UV/秒）。Scroll で画像を繰り返して貼る。
    DirectX::SimpleMath::Vector2 UvScroll = DirectX::SimpleMath::Vector2::Zero;

    // ----- 色と合成 -----
    DirectX::SimpleMath::Color StartColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f);
    DirectX::SimpleMath::Color EndColor = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 0.0f);
    float FadeInEnd = 0.0f;
    float FadeOutStart = 0.0f;
    ParticleCurve AlphaCurve = ParticleCurve::Linear;
    bool IsAdditive = false;
    // 不透明な物との距離がこの値（ワールド単位）より近いほど薄くする。0 は使わない。
    float SoftDistance = 0.0f;
    bool IsSandTintEnabled = false;
};
