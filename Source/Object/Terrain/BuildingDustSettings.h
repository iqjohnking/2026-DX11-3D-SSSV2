#pragma once

/// 建物と足場の面に重ねる砂ぼこりの調整値。ステージ全体で共通。並びは HLSL の BuildingDustBuffer と同じ。
struct BuildingDustSettings
{
    /// 壁と上面の砂の層の不透明度（0〜100）。0 で見えなくなり、100 で不透明。画像の透明な所は透けたまま。
    float SideStrength = 100.0f;
    float TopStrength = 100.0f;
    /// 画像一枚が占める横幅（ワールド単位）。
    float Width = 12.0f;
    /// 画像一枚が占める高さ（ワールド単位）。面の下端から測り、これより上は画像の上半分を折り返して続ける。
    float Height = 6.0f;
    bool operator==(const BuildingDustSettings&) const = default;
};
