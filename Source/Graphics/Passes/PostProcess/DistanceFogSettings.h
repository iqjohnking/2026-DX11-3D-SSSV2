#pragma once

#include <SimpleMath.h>

/// 関卡ごとの距離霧。色は関卡の backgroundColor（リニア）を使う。Strength が 0 なら描画しない。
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

/// 低空の沙塵の紗幕。地面ほど濃く高さで薄れる層を視線に沿って積み、風下へ流れる筋の雑音で濃淡を付ける。
/// 霧と同じ全画面処理で、空（地平線付近）にも掛かる。流れる向きは関卡の wind。Strength 0 は無効。
struct DustVeilSettings
{
    // リニア色。
    DirectX::SimpleMath::Vector3 Color{0.78f, 0.62f, 0.46f};
    // 最も濃いときに混ぜる割合。
    float Strength = 0.0f;
    // 層の厚さ（ワールド単位）。この高さごとに濃さが約 1/e になる。世界の高さ 0 を地面とする。
    float Height = 5.0f;
    // カメラからこの距離より近い所には掛けない（2 倍の距離で全量）。手前の角色を覆わないため。
    float Start = 6.0f;
    // 筋の細かさ（1/ワールド単位、風の向き）。横方向は 4 倍細かい。
    float StreakScale = 0.04f;
    // 筋が流れる速さ（ワールド単位/秒）。
    float Speed = 10.0f;
    // 実行時に場面が入れる値。設定ファイルには書かない。
    float Travel = 0.0f;
    DirectX::SimpleMath::Vector2 WindDirection{1.0f, 0.0f};
    bool operator==(const DustVeilSettings&) const = default;
};
