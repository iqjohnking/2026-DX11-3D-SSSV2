#pragma once

#include <SimpleMath.h>

// 勝利演出の構図。主役の向きを基準にした位置と注視点のずれ、移動にかける時間。
struct VictoryCameraSettings
{
    DirectX::SimpleMath::Vector3 PositionOffset{};
    DirectX::SimpleMath::Vector3 LookAtOffset{};
    float DurationSeconds = 0.0f;
};
