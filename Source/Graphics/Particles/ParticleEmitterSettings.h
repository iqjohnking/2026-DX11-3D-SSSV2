#pragma once

#include <cstddef>

#include <SimpleMath.h>

/// 初速を軸ごとの範囲、球状、半球状のいずれかから抽選する。
enum class ParticleVelocityMode
{
    AxisRange,
    Sphere,
    Hemisphere,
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
    // 板の長手を発射時の向きの局部 +X へそろえ、面はカメラへ向ける。速度とは無関係で、動かない板にも向きを与える。
    Axis,
    // Axis と同じだが、長手を発射時の向きの局部 +Y へそろえる。発射元の向き（例：剣身）に沿って細長い板を並べる用。
    AxisY,
    // 世界の水平面に寝かせた板。長手は水平方向の速度（ほぼ 0 なら発射時の向きの局部 +X）。カメラへは向けない。
    Ground,
    // ローカル XY・XZ・YZ 平面に板を1枚ずつ置く。
    TriPlane,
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
    ParticleFacing Facing = ParticleFacing::CameraPlane;
    // 交差する2枚だけを交線（ローカル X 軸）まわりに回す角度。
    float CrossRollDegrees = 0.0f;
    // 直交する3枚の板をまとめて回す角度。
    DirectX::SimpleMath::Vector3 TriPlaneRotationDegrees = DirectX::SimpleMath::Vector3::Zero;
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
    // 速度の減衰（1/秒）。毎秒 exp(-Drag) 倍になる。0 は減衰しない。
    float Drag = 0.0f;
    ParticleCurve ScaleCurve = ParticleCurve::Linear;
    ParticleCurve AlphaCurve = ParticleCurve::Linear;
    // 大きさに掛ける軸ごとの倍率。板は x が横・y が縦、Mesh は xyz。
    DirectX::SimpleMath::Vector3 StartScaleAxes = DirectX::SimpleMath::Vector3::One;
    DirectX::SimpleMath::Vector3 EndScaleAxes = DirectX::SimpleMath::Vector3::One;
    // Velocity と Ground の板で、速さ 1（単位/秒）あたりに足す長さ。
    float VelocityStretch = 0.0f;
    // 画像の流れる速さ（UV/秒）。0 以外は画像を繰り返して貼る。
    DirectX::SimpleMath::Vector2 UvScroll = DirectX::SimpleMath::Vector2::Zero;
    // 不透明な物との距離がこの値（ワールド単位）より近いほど薄くする。0 は使わない。
    float SoftDistance = 0.0f;
    // 侵蝕：画像の alpha を灰色の遮罩として読み、寿命に合わせて上がる門檻より低い所を切る。縁は硬く、半透明にしない。
    // Mesh の発射元では使わない。
    bool IsErosionEnabled = false;
    float ErosionStart = 0.0f;
    float ErosionEnd = 0.0f;
    ParticleCurve ErosionCurve = ParticleCurve::Linear;
    // true は毎フレーム、地面の高さ + 発射時の spawnHeight へ高さを合わせる（ParticleManager に地面の問い合わせがある時だけ）。
    // 追従先を持つ発射元では使わない。
    bool IsGroundFollowEnabled = false;
    // 発射後この秒数の間、発射元の移動に合わせて粒子も動かす。0 は発射位置に残す。追従先を持つ発射元では使わない。
    float FollowSeconds = 0.0f;
    // 発射時に、発射元へ与えられた速度（命中した相手のノックバックなど）を初速へ足す割合。0 は足さない。
    float InheritVelocity = 0.0f;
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
    // 粒子ごとにアトラスの行を一つ選び、その行の中でコマを再生する（行＝見た目の種類、列＝時間）。
    // atlasFrameStart 0、frameCount は atlasColumns 以下で使う。
    bool IsAtlasRowRandom = false;
    float FrameOffsetMin = 0.0f;
    float FrameOffsetMax = 0.0f;

    // true は寿命に合わせて全画像・全コマを順番に再生する。
    bool IsTextureSequenceEnabled = false;
    float AnimationLoopSeconds = 0.0f;
    bool IsAdditive = false;
    bool IsSandTintEnabled = false;
    bool IsFrameAspectRatioUsed = false;

    // 0 は手動発射だけ。連続発射は秒間隔で指定する。
    float SpawnInterval = 0.0f;
    int SpawnCountMin = 0;
    int SpawnCountMax = 0;
    std::size_t MaxParticles = 1024;
};
