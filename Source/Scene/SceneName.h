#pragma once

/// 場面の識別子。Title は遊びの流れで使う標題（今は砂漠の開場）。StartMenuTitle と ShowcaseTitle は通常の流れから外し、Scenes メニューからだけ開く。
enum class SceneName
{
    Title,
    GAME,
    RESULT,
    StartMenuTitle,
    ShowcaseTitle
};

constexpr const char* GetSceneNameText(SceneName name)
{
    switch (name)
    {
    case SceneName::Title: return "Title: desert opening 2026-12-10";
    case SceneName::StartMenuTitle: return "Title: start menu 2026-10-25";
    case SceneName::ShowcaseTitle: return "Title: character showcase 2026-11-14";
    case SceneName::GAME: return "Game";
    case SceneName::RESULT: return "Result screen 2026-10-25";
    default: return "UNKNOWN";
    }
}
