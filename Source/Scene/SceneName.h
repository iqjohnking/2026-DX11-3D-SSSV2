#pragma once

/// 場面の識別子。LegacyTitle と SilhouetteTitle は通常の流れから外し、Scenes ウィンドウからだけ開く。
enum class SceneName
{
    Title,
    GAME,
    RESULT,
    LegacyTitle,
    SilhouetteTitle
};

constexpr const char* GetSceneNameText(SceneName name)
{
    switch (name)
    {
    case SceneName::Title: return "TITLE";
    case SceneName::LegacyTitle: return "LEGACY TITLE";
    case SceneName::SilhouetteTitle: return "SILHOUETTE TITLE";
    case SceneName::GAME: return "GAME";
    case SceneName::RESULT: return "RESULT";
    default: return "UNKNOWN";
    }
}
