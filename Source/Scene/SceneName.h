#pragma once

/// 旧タイトルと新タイトルを別々に選べる場面の識別子。
enum class SceneName
{
    TITLE,
    GAME,
    RESULT,
    TitleShowcase
};

constexpr const char* GetSceneNameText(SceneName name)
{
    switch (name)
    {
    case SceneName::TITLE: return "TITLE";
    case SceneName::TitleShowcase: return "TITLE SHOWCASE";
    case SceneName::GAME: return "GAME";
    case SceneName::RESULT: return "RESULT";
    default: return "UNKNOWN";
    }
}
