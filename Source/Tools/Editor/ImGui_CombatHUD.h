#pragma once

#include <nlohmann/json.hpp>
#include <string>

class Camera;
class GameUIManager;
struct GameUIState;
struct UiTextData;

/// 編集中の値とプレビューは、このゲームシーンの間だけ保持する。
class ImGui_CombatHUD final
{
public:
    void Draw(GameUIManager& hud, const UiTextData& texts, const Camera& camera, GameUIState& state);

private:
    bool Apply(const nlohmann::ordered_json& document, GameUIManager& hud, const UiTextData& texts);
    void Reload(GameUIManager& hud, const UiTextData& texts);
    nlohmann::ordered_json m_Draft;
    nlohmann::ordered_json m_Saved;
    std::string m_Error;
    int m_Section = 2;
    bool m_HasLoaded = false;
    bool m_IsPreviewEnabled = false;
    bool m_IsRetrySelected = true;
    int m_PreviewHealth = 50;
    float m_LockOnProgress = 1.0f;
    float m_WarningProgress = 0.0f;
    bool m_IsParryWarningPreviewed = false;
    double m_ReplayStart = -1.0;
};
