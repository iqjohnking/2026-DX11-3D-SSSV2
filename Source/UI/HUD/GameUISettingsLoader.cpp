#include "UI/HUD/GameUISettingsLoader.h"

#include <algorithm>
#include <string>

#include "File/JsonData.h"

bool GameUISettingsLoader::Load(GameUISettings& outSettings, std::string& error)
{
    const std::string path = "assets/settings/game_ui.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "referenceWidth", "referenceHeight", "lockOn", "health", "victory"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        GameUISettings settings;
        JsonData::ReadPositive(document, "referenceWidth", settings.ReferenceWidth, path);
        JsonData::ReadPositive(document, "referenceHeight", settings.ReferenceHeight, path);

        const nlohmann::json& lockOn = JsonData::Object(document, "lockOn", path);
        const std::string lockPath = path + ".lockOn";
        JsonData::CheckKeys(lockOn, {"size", "thickness", "color"}, true, lockPath);
        JsonData::ReadPositive(lockOn, "size", settings.LockOn.Size, lockPath);
        JsonData::ReadPositive(lockOn, "thickness", settings.LockOn.Thickness, lockPath);
        JsonData::ReadColor01(lockOn, "color", settings.LockOn.Color, lockPath);
        if (settings.LockOn.Size > std::min(settings.ReferenceWidth, settings.ReferenceHeight))
        {
            JsonData::Fail(lockPath + ".size", "must fit the reference resolution.");
        }
        if (settings.LockOn.Thickness >= settings.LockOn.Size * 0.5f)
        {
            JsonData::Fail(lockPath + ".thickness", "must be less than half of size.");
        }

        const nlohmann::json& health = JsonData::Object(document, "health", path);
        const std::string healthPath = path + ".health";
        JsonData::CheckKeys(health, {"left", "top", "fontSize", "shadowOffset", "color", "shadowColor"}, true, healthPath);
        JsonData::ReadNonNegative(health, "left", settings.Health.Left, healthPath);
        JsonData::ReadNonNegative(health, "top", settings.Health.Top, healthPath);
        JsonData::ReadPositive(health, "fontSize", settings.Health.FontSize, healthPath);
        JsonData::ReadNonNegative(health, "shadowOffset", settings.Health.ShadowOffset, healthPath);
        JsonData::ReadColor01(health, "color", settings.Health.Color, healthPath);
        JsonData::ReadColor01(health, "shadowColor", settings.Health.ShadowColor, healthPath);
        if (settings.Health.Left >= settings.ReferenceWidth || settings.Health.Top + settings.Health.FontSize > settings.ReferenceHeight)
        {
            JsonData::Fail(healthPath, "left, top and fontSize must fit the reference resolution.");
        }
        const std::string victoryPath = path + ".victory";
        const nlohmann::json& victory = JsonData::Object(document, "victory", path);
        JsonData::CheckKeys(victory, {"text", "confirmText", "fontSize", "topRatio", "confirmFontSize", "confirmTopRatio", "color"}, true, victoryPath);
        JsonData::Read(victory, "text", settings.Victory.Text, victoryPath);
        JsonData::Read(victory, "confirmText", settings.Victory.ConfirmText, victoryPath);
        if (settings.Victory.Text.empty() || settings.Victory.ConfirmText.empty())
        {
            JsonData::Fail(victoryPath, "text and confirmText must not be empty.");
        }
        JsonData::ReadPositive(victory, "fontSize", settings.Victory.FontSize, victoryPath);
        JsonData::ReadNonNegative(victory, "topRatio", settings.Victory.TopRatio, victoryPath);
        JsonData::ReadPositive(victory, "confirmFontSize", settings.Victory.ConfirmFontSize, victoryPath);
        JsonData::ReadNonNegative(victory, "confirmTopRatio", settings.Victory.ConfirmTopRatio, victoryPath);
        JsonData::ReadColor01(victory, "color", settings.Victory.Color, victoryPath);
        if (settings.Victory.TopRatio > 1.0f || settings.Victory.ConfirmTopRatio > 1.0f)
        {
            JsonData::Fail(victoryPath, "topRatio and confirmTopRatio must be 0 to 1.");
        }
        outSettings = settings;
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
