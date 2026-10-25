#include "GameUISettingsLoader.h"

#include <algorithm>
#include "JsonData.h"

bool GameUISettingsLoader::Load(GameUISettings& outSettings, std::string& error)
{
    const std::string path = "assets/settings/game_ui.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "referenceWidth", "referenceHeight", "lockOn", "health", "victory"}, true, path);
        JsonData::RequireFormatVersion(document, 1, path);
        GameUISettings settings;
        const auto readNumber = [](const nlohmann::json& object, const char* key, float& value, const std::string& context, bool positive)
        {
            JsonData::Read(object, key, value, context);
            if (positive ? value <= 0.0f : value < 0.0f)
                JsonData::Fail(context + "." + key, positive ? "expected a positive number." : "expected a nonnegative number.");
        };
        const auto readColor = [](const nlohmann::json& object, const char* key, DirectX::SimpleMath::Color& value, const std::string& context)
        {
            JsonData::Read(object, key, value, context);
            for (float component : {value.x, value.y, value.z, value.w})
                if (component < 0.0f || component > 1.0f) JsonData::Fail(context + "." + key, "expected RGBA in [0, 1].");
        };
        readNumber(document, "referenceWidth", settings.ReferenceWidth, path, true);
        readNumber(document, "referenceHeight", settings.ReferenceHeight, path, true);

        const nlohmann::json& lockOn = JsonData::Object(document, "lockOn", path);
        const std::string lockPath = path + ".lockOn";
        JsonData::CheckKeys(lockOn, {"size", "thickness", "color"}, true, lockPath);
        readNumber(lockOn, "size", settings.LockOn.Size, lockPath, true);
        readNumber(lockOn, "thickness", settings.LockOn.Thickness, lockPath, true);
        readColor(lockOn, "color", settings.LockOn.Color, lockPath);
        if (settings.LockOn.Size > std::min(settings.ReferenceWidth, settings.ReferenceHeight))
            JsonData::Fail(lockPath + ".size", "must fit the reference resolution.");
        if (settings.LockOn.Thickness >= settings.LockOn.Size * 0.5f)
            JsonData::Fail(lockPath + ".thickness", "must be less than half of size.");

        const nlohmann::json& health = JsonData::Object(document, "health", path);
        const std::string healthPath = path + ".health";
        JsonData::CheckKeys(health, {"left", "top", "fontSize", "shadowOffset", "color", "shadowColor"}, true, healthPath);
        readNumber(health, "left", settings.Health.Left, healthPath, false);
        readNumber(health, "top", settings.Health.Top, healthPath, false);
        readNumber(health, "fontSize", settings.Health.FontSize, healthPath, true);
        readNumber(health, "shadowOffset", settings.Health.ShadowOffset, healthPath, false);
        readColor(health, "color", settings.Health.Color, healthPath);
        readColor(health, "shadowColor", settings.Health.ShadowColor, healthPath);
        if (settings.Health.Left >= settings.ReferenceWidth || settings.Health.Top + settings.Health.FontSize > settings.ReferenceHeight)
            JsonData::Fail(healthPath, "left, top and fontSize must fit the reference resolution.");
        const std::string victoryPath = path + ".victory";
        const nlohmann::json& victory = JsonData::Object(document, "victory", path);
        JsonData::CheckKeys(victory, {"text", "confirmText", "fontSize", "topRatio", "confirmFontSize", "confirmTopRatio", "color"}, true, victoryPath);
        JsonData::Read(victory, "text", settings.Victory.Text, victoryPath);
        JsonData::Read(victory, "confirmText", settings.Victory.ConfirmText, victoryPath);
        if (settings.Victory.Text.empty() || settings.Victory.ConfirmText.empty()) JsonData::Fail(victoryPath, "text and confirmText must not be empty.");
        readNumber(victory, "fontSize", settings.Victory.FontSize, victoryPath, true);
        readNumber(victory, "topRatio", settings.Victory.TopRatio, victoryPath, false);
        readNumber(victory, "confirmFontSize", settings.Victory.ConfirmFontSize, victoryPath, true);
        readNumber(victory, "confirmTopRatio", settings.Victory.ConfirmTopRatio, victoryPath, false);
        readColor(victory, "color", settings.Victory.Color, victoryPath);
        if (settings.Victory.TopRatio > 1.0f || settings.Victory.ConfirmTopRatio > 1.0f)
            JsonData::Fail(victoryPath, "topRatio and confirmTopRatio must be 0 to 1.");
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
