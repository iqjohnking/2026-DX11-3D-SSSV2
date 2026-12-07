#pragma once

/// 調整値は rendering.json。初期値は効果を無効にする中性値。
struct BloomSettings
{
    bool IsEnabled = false;
    float Threshold = 0.0f;
    float Intensity = 0.0f;
    int BlurIterations = 1;
    // true なら RGB の最大値、false なら輝度で閾値と比べる。最大値では赤や青も低い明るさで光る。
    bool IsMaxChannelExtractionEnabled = false;
    bool operator==(const BloomSettings&) const = default;
};

/// 色補正の有効状態、コントラスト、彩度と色温度。
struct ColorGradingSettings
{
    bool IsEnabled = false;
    float Contrast = 1.0f;
    float Saturation = 1.0f;
    float Temperature = 0.0f;
    bool operator==(const ColorGradingSettings&) const = default;
};

/// 最終画像に FXAA を適用するかどうかの設定。
struct FxaaSettings
{
    bool IsEnabled = false;
    bool operator==(const FxaaSettings&) const = default;
};
