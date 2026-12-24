#pragma once

#include <string>
#include <vector>
#include <SimpleMath.h>

/// 閉じた姿勢を基準にした扉の落下、揺れと煙の設定。
struct StageDoorDefinition
{
    float OpenSeconds = 0.0f;
    float DropDistance = 0.0f;
    float ShakeDistance = 0.0f;
    float ShakeFrequency = 0.0f;
    std::string SmokeEffect;
    std::vector<DirectX::SimpleMath::Vector3> SmokePositions;
    bool operator==(const StageDoorDefinition&) const = default;
};
