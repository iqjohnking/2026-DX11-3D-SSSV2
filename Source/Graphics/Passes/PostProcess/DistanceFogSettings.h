#pragma once

// 関卡ごとの距離霧。色は関卡の backgroundColor（リニア）を使う。Strength が 0 なら描画しない。
struct DistanceFogSettings
{
    float Start = 0.0f;
    float End = 0.0f;
    float Strength = 0.0f;
    bool operator==(const DistanceFogSettings&) const = default;
};
