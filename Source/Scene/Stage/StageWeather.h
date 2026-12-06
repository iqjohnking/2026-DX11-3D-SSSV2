#pragma once

enum class StageWeather { None, Sand, Rain, Snow };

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
