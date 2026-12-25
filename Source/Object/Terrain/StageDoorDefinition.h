#pragma once

#include <string>
#include <vector>
#include <SimpleMath.h>

/// 閉じた姿勢を基準にした扉の落下、揺れと煙の設定。
struct StageDoorDefinition
{
    /// 開き切るまでの秒数。閉じる時も同じ秒数を使う。
    float OpenSeconds = 0.0f;
    float DropDistance = 0.0f;
    float ShakeDistance = 0.0f;
    float ShakeFrequency = 0.0f;
    std::string SmokeEffect;
    std::vector<DirectX::SimpleMath::Vector3> SmokePositions;
    /// true なら開いた状態で始まり、機関が閉じるまで通れる。
    bool StartsOpen = false;
    bool operator==(const StageDoorDefinition&) const = default;
};
