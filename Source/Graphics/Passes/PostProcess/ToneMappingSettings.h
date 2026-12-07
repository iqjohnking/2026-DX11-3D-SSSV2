#pragma once

/// 調整値は assets/settings/rendering.json に置く。既定値は Tone Mapping を使わない中性値。
struct ToneMappingSettings
{
    bool IsEnabled = false;
    float Exposure = 1.0f;

    bool operator==(const ToneMappingSettings&) const = default;
};
