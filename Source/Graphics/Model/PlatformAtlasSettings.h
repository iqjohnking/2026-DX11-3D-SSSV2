#pragma once

/// 建物の共通画像を左上から数える。右端と下端のマスも選択範囲に含む。
struct AtlasCellRect
{
    int Left = 0;
    int Top = 0;
    int Right = 0;
    int Bottom = 0;
    bool operator==(const AtlasCellRect&) const = default;
};

/// 平台の上面と側面に使うアトラス領域と、一マスのワールド寸法。
struct PlatformAtlasSettings
{
    static constexpr int kGridSize = 8;
    static constexpr const char* kTexturePath = "assets/model/buildings/diffuse_.png";
    AtlasCellRect Top;
    AtlasCellRect Sides;
    float UnitsPerCell = 1.0f;
    bool operator==(const PlatformAtlasSettings&) const = default;
};
