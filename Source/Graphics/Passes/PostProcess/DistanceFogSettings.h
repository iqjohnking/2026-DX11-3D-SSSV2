#pragma once

#include <SimpleMath.h>

// 関卡ごとの距離霧。色は関卡の backgroundColor（リニア）を使う。Strength が 0 なら描画しない。
struct DistanceFogSettings
{
    // 砂塵の雑音はこの格子数ごとに同じ模様へ戻る（DistanceFogPS.hlsl の kDustPeriod と同じ）。流れた量はこの周期で巻き戻す。
    static constexpr float kDustNoisePeriod = 64.0f;
    float Start = 0.0f;
    float End = 0.0f;
    float Strength = 0.0f;
    // 霧の濃さを、風下へ流れる大きな雑音で揺らす（遠景の砂塵）。DustStrength 0 は無効。流れる向きは関卡の wind。
    float DustStrength = 0.0f;
    // 雑音の細かさ（1/ワールド単位）。0.03 で約 33 単位の塊。dust を書いた関卡では正の値が必須で、0 は砂塵なし。
    float DustScale = 0.0f;
    // 塊が流れる速さ（ワールド単位/秒）。
    float DustSpeed = 0.0f;
    // 実行時に場面が入れる、雑音が流れた量（ワールド単位の XZ）。設定ファイルには書かない。
    DirectX::SimpleMath::Vector2 DustOffset{};
    bool operator==(const DistanceFogSettings&) const = default;
};
