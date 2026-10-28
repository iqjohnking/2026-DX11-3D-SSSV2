#pragma once

// ゲームで使用する三つの場面の識別子。
enum class SceneName
{
    TITLE,
    GAME,
    RESULT
};

constexpr const char* GetSceneNameText(SceneName name)
{
    switch (name)
    {
    case SceneName::TITLE: return "TITLE";
    case SceneName::GAME: return "GAME";
    case SceneName::RESULT: return "RESULT";
    default: return "UNKNOWN";
    }
}
