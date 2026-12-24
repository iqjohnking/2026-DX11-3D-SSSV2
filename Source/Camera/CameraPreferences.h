#pragma once

/// 本機設定のうちカメラ操作に使う値。倍率 1・反転なしが作者設定のままの中性値。
struct CameraPreferences
{
    /// true はカメラの視線を移動の基準にする。false は Arm の水平角を使う。
    bool IsCameraViewMovementEnabled = false;
    bool IsLookXInverted = false;
    bool IsLookYInverted = false;
    bool IsMouseXInverted = false;
    bool IsMouseYInverted = false;
    float MouseSensitivity = 1.0f;
    float LookSensitivity = 1.0f;
    /// 移動中の自動旋回の速さ。0 で自動旋回しない。
    float AutoTurnSpeed = 1.0f;
};
