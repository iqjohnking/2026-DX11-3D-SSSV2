#pragma once

#include <SimpleMath.h>

/// 勝利演出の構図。主役のローカル座標で指定するカメラ位置と注視点、移動にかける秒数。
struct VictoryCameraSettings
{
    DirectX::SimpleMath::Vector3 PositionOffset{};
    DirectX::SimpleMath::Vector3 LookAtOffset{};
    float DurationSeconds = 0.0f;
};
