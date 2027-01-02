#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <SimpleMath.h>

/// ロック中のカメラ移動と構図。調整値は所有キャラクターの JSON から受け取る。
struct CameraLockFramingSettings
{
    float NearLookDistance = 0.0f;
    float FarLookDistance = 0.0f;
    float ArmYawSpeed = 0.0f;
    float ArmYawBoostStartDegrees = 0.0f;
    float ArmYawBoostRatePerSecond = 0.0f;
    // ロック中に Arm の俯角を寄せる先（度、正で見下ろす）と、その速さ。
    float ArmPitchDegrees = 0.0f;
    float ArmPitchSpeed = 0.0f;
    // 敵を見上げる角度のうち、俯角から差し引く割合（0 で高さを無視、1 で仰角ぶん下から見上げる）。
    float ArmPitchHeightScale = 0.0f;
    float MinArmLength = 0.0f;
    float MaxArmLength = 0.0f;
    float ArmDistanceScale = 0.0f;
    float ArmLengthSpeed = 0.0f;
    float LockLookSpeed = 0.0f;
    float LockLookRecenterRatePerSecond = 0.0f;
    float UnlockLookSpeed = 0.0f;
};

/// 動作の特殊運鏡が通常の構図へ足す量。CameraShotPlayer が混合の重みを掛けてから渡す。
/// Position と LookAt は別々に加える。x はカメラの右、y はワールドの上、z は視線を水平に投影した前方。
/// Pitch は正でカメラが上がって見下ろす。
struct CameraShotOffset
{
    DirectX::SimpleMath::Vector3 Position{};
    DirectX::SimpleMath::Vector3 LookAt{};
    float ArmLength = 0.0f;
    float FieldOfViewDegrees = 0.0f;
    float YawDegrees = 0.0f;
    float PitchDegrees = 0.0f;
    // 描画時だけ加える。正で画面が時計回りに傾く。
    float RollDegrees = 0.0f;
    float FieldOfViewReduction = 0.0f;
    float TargetFocus = 0.0f;
};

/// Medium と Heavy の命中で使う描画用カメラの揺れ。
struct CameraShakeSettings
{
    struct Profile
    {
        float AmplitudeDegrees = 0.0f;
        float DurationSeconds = 0.0f;
        // 揺れの間に、注視点が円を描く回数。
        float Cycles = 0.0f;
    };

    Profile Medium{};
    Profile Heavy{};
};

/// 動作が始める運鏡。既定はゲーム時間で、混合はどちらも smoothstep。
/// 維持時間が過ぎるか動作が終わると退出する。退出が 0 秒なら次の運鏡更新で重みが 0 になる。
/// 前方ダッシュからそのまま走る場合、IsHeldThroughRun の運鏡は走行終了まで保つ。
struct CameraShotSettings
{
    CameraShotOffset Offset;
    float BlendInSeconds = 0.0f;
    float HoldSeconds = 0.0f;
    // true なら HoldSeconds を使わず、Action が終わるまで維持する（ジャスト回避のスローなど、長さが別の設定で決まる動作向け）。
    bool IsHeldUntilActionEnd = false;
    float BlendOutSeconds = 0.0f;
    // 前方ダッシュで開始した運鏡を、接続した走行が終わるまで維持する。
    bool IsHeldThroughRun = false;
    bool IsRealTime = false;
    bool IsBlendedFromZero = false;

    struct RelativeView
    {
        float Distance = 0.0f;
        float Height = 0.0f;
        float LookAtHeight = 0.0f;
        bool IsTargetAxisEnabled = false;
        float AxisAngleDegrees = 0.0f;
        float TargetRatio = 0.0f;
        float FieldOfViewDegrees = 0.0f;
    };
    std::optional<RelativeView> CharacterRelative;
    CameraShakeSettings::Profile Shake{};
};

/// 遮蔽で淡化する物体の分類。分類ごとに淡化の見た目を持つ。淡化するかどうかは物体ごとの設定で決める。
enum class CameraOcclusionGroup { Ground, Terrain, Enemy, Count };

/// 遮蔽物の不透明度と、淡化・復帰の速さ。
struct CameraOcclusionSettings
{
    struct Profile
    {
        float Opacity = 1.0f;
        float FadeRatePerSecond = 0.0f;
        float RestoreRatePerSecond = 0.0f;
    };

    bool IsEnabled = false;
    std::array<Profile, static_cast<std::size_t>(CameraOcclusionGroup::Count)> Groups{};

    Profile& Get(CameraOcclusionGroup group) { return Groups[static_cast<std::size_t>(group)]; }
    const Profile& Get(CameraOcclusionGroup group) const { return Groups[static_cast<std::size_t>(group)]; }
};

/// 移動中に、水平角を進行方向の後ろへ回す自動旋回。
struct CameraAutoTurnSettings
{
    // 視線の真横へ移動している時の旋回の速さ（度/秒）。プレイヤー設定の倍率を掛ける。
    float YawSpeedDegrees = 0.0f;
    // プレイヤーが視点を動かした後、自動旋回を再開するまでの秒数。
    float ResumeDelaySeconds = 0.0f;
    // 視点を動かしたとみなす量。これより小さい動きでは自動旋回を止めない。
    // マウスは続けて回した角度（度）、スティックは感度を掛ける前の傾き（0～1）。
    float ManualMouseDegrees = 0.0f;
    float ManualStickAmount = 0.0f;
};

/// 全ステージで共用するゲームプレイカメラの設定。
struct GameplayCameraSettings
{
    CameraShakeSettings HitShake{};
    CameraOcclusionSettings Occlusion{};
    CameraAutoTurnSettings AutoTurn{};
};

/// ゲームプレイ中の追従、旋回、支点と注視点の位置を設定する。
struct GameplayCameraControllerSettings
{
    float YawSpeedDegrees = 120.0f;
    float PitchSpeedDegrees = 90.0f;
    float MouseRadiansPerPixel = 0.005f;
    float MouseTurnEaseInSeconds = 0.0f;
    float MinPitchDegrees = -75.0f;
    float MaxPitchDegrees = 75.0f;
    float InitialPitchDegrees = 12.0f;
    // ボタンで視角を背後へ戻すのにかける秒数（実時間なので、スローの影響を受けない）。0 なら即座に戻す。
    float ResetSeconds = 0.25f;
    bool IsXInverted = false;
    bool IsYInverted = false;
    // 注視点は Arm の支点と独立したワールド座標オフセット。
    DirectX::SimpleMath::Vector3 LookAtOffset{0.0f, 1.0f, 0.0f};
    // カメラの位置を変えずに視線だけを上へ向ける角度（度）。正で主役が画面の下へ寄り、Arm が縮んでも注視点の画面上の高さは変わらない。
    float ViewPitchOffsetDegrees = 0.0f;
};
