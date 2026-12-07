#pragma once

/// 本機設定のうちカメラ操作に使う値。倍率 1・反転なしが作者設定のままの中性値。
struct CameraPreferences
{
    /// true はカメラの視線を移動の基準にし、移動中に視点入力がなければカメラが主役へ向く。false は Arm の水平角を使う。
    bool IsCameraViewMovementEnabled = false;
    bool IsLookXInverted = false;
    bool IsLookYInverted = false;
    bool IsMouseXInverted = false;
    bool IsMouseYInverted = false;
    float MouseSensitivity = 1.0f;
    float LookSensitivity = 1.0f;
};
