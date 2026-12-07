#pragma once

enum class StageWeather { None, Sand, Rain, Snow };

/// 天気の JSON 用識別子、エディター表示名と粒子プリセットを対応付ける。
struct StageWeatherType
{
    StageWeather Type;
    const char* Key;
    const char* Label;
    const char* ParticlePreset;
};

inline constexpr StageWeatherType kStageWeatherTypes[] = {
    { StageWeather::None, "none", "None", nullptr },
    { StageWeather::Sand, "sand", "Blowing sand", "DesertSandDrift" },
    { StageWeather::Rain, "rain", "Rain", "Rain" },
    { StageWeather::Snow, "snow", "Snow", "Snow" }
};
