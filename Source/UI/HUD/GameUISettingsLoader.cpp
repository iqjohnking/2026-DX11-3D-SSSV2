#include "UI/HUD/GameUISettingsLoader.h"

#include <algorithm>
#include <string>

#include "File/JsonData.h"

bool GameUISettingsLoader::Load(GameUISettings& outSettings, std::string& error)
{
    try
    {
        outSettings = Decode(JsonData::LoadAsset(kPath));
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

GameUISettings GameUISettingsLoader::Decode(const nlohmann::json& document)
{
    const std::string path = kPath;
    JsonData::CheckKeys(document, {"formatVersion", "referenceWidth", "referenceHeight", "lockOn", "health", "victory", "gameOver", "justEvade", "meleeWarning"}, true, path);
    JsonData::RequireFormatVersion(document, 1, path);
    GameUISettings settings;
    JsonData::ReadPositive(document, "referenceWidth", settings.ReferenceWidth, path);
    JsonData::ReadPositive(document, "referenceHeight", settings.ReferenceHeight, path);

    const nlohmann::json& lockOn = JsonData::Object(document, "lockOn", path);
    const std::string lockPath = path + ".lockOn";
    JsonData::CheckKeys(lockOn, {"texture", "startSize", "lockedSize", "rotationDegrees", "animationSeconds", "startColor", "lockedColor"}, true, lockPath);
    JsonData::Read(lockOn, "texture", settings.LockOn.Texture, lockPath);
    if (settings.LockOn.Texture.empty())
    {
        JsonData::Fail(lockPath + ".texture", "must not be empty.");
    }
    JsonData::ReadPositive(lockOn, "startSize", settings.LockOn.StartSize, lockPath);
    JsonData::ReadPositive(lockOn, "lockedSize", settings.LockOn.LockedSize, lockPath);
    JsonData::Read(lockOn, "rotationDegrees", settings.LockOn.RotationDegrees, lockPath);
    JsonData::ReadPositive(lockOn, "animationSeconds", settings.LockOn.AnimationSeconds, lockPath);
    JsonData::ReadColor01(lockOn, "startColor", settings.LockOn.StartColor, lockPath);
    JsonData::ReadColor01(lockOn, "lockedColor", settings.LockOn.LockedColor, lockPath);

    const std::string warningPath = path + ".meleeWarning";
    const nlohmann::json& warning = JsonData::Object(document, "meleeWarning", path);
    JsonData::CheckKeys(warning, {"startLength", "thinThickness", "peakThickness", "outwardOffset", "opacity"}, false, warningPath);
    JsonData::ReadPositive(warning, "startLength", settings.MeleeWarning.StartLength, warningPath);
    JsonData::ReadPositive(warning, "thinThickness", settings.MeleeWarning.ThinThickness, warningPath);
    JsonData::ReadPositive(warning, "peakThickness", settings.MeleeWarning.PeakThickness, warningPath);
    JsonData::ReadNonNegative(warning, "outwardOffset", settings.MeleeWarning.OutwardOffset, warningPath);
    JsonData::ReadNonNegative(warning, "opacity", settings.MeleeWarning.Opacity, warningPath);
    if (settings.MeleeWarning.Opacity > 1.0f)
    {
        JsonData::Fail(warningPath + ".opacity", "must be 0 to 1.");
    }
    if (settings.MeleeWarning.PeakThickness < settings.MeleeWarning.ThinThickness)
    {
        JsonData::Fail(warningPath + ".peakThickness", "must be at least thinThickness.");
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
    const std::string gameOverPath = path + ".gameOver";
    const nlohmann::json& gameOver = JsonData::Object(document, "gameOver", path);
    JsonData::CheckKeys(gameOver, {"text", "retryText", "titleText", "fontSize", "topRatio", "itemFontSize", "itemTopRatio", "itemSpacingRatio", "color", "itemColor", "selectedItemColor"}, true, gameOverPath);
    JsonData::Read(gameOver, "text", settings.GameOver.Text, gameOverPath);
    JsonData::Read(gameOver, "retryText", settings.GameOver.RetryText, gameOverPath);
    JsonData::Read(gameOver, "titleText", settings.GameOver.TitleText, gameOverPath);
    if (settings.GameOver.Text.empty() || settings.GameOver.RetryText.empty() || settings.GameOver.TitleText.empty())
    {
        JsonData::Fail(gameOverPath, "text, retryText and titleText must not be empty.");
    }
    JsonData::ReadPositive(gameOver, "fontSize", settings.GameOver.FontSize, gameOverPath);
    JsonData::ReadNonNegative(gameOver, "topRatio", settings.GameOver.TopRatio, gameOverPath);
    JsonData::ReadPositive(gameOver, "itemFontSize", settings.GameOver.ItemFontSize, gameOverPath);
    JsonData::ReadNonNegative(gameOver, "itemTopRatio", settings.GameOver.ItemTopRatio, gameOverPath);
    JsonData::ReadPositive(gameOver, "itemSpacingRatio", settings.GameOver.ItemSpacingRatio, gameOverPath);
    JsonData::ReadColor01(gameOver, "color", settings.GameOver.Color, gameOverPath);
    JsonData::ReadColor01(gameOver, "itemColor", settings.GameOver.ItemColor, gameOverPath);
    JsonData::ReadColor01(gameOver, "selectedItemColor", settings.GameOver.SelectedItemColor, gameOverPath);
    if (settings.GameOver.TopRatio > 1.0f || settings.GameOver.ItemTopRatio + settings.GameOver.ItemSpacingRatio > 1.0f)
    {
        JsonData::Fail(gameOverPath, "topRatio and the item rows must be within 0 to 1.");
    }
    const std::string justEvadePath = path + ".justEvade";
    const nlohmann::json& justEvade = JsonData::Object(document, "justEvade", path);
    JsonData::CheckKeys(justEvade, {"fontSize", "topRatio"}, true, justEvadePath);
    JsonData::ReadPositive(justEvade, "fontSize", settings.JustEvade.FontSize, justEvadePath);
    JsonData::ReadNonNegative(justEvade, "topRatio", settings.JustEvade.TopRatio, justEvadePath);
    if (settings.JustEvade.TopRatio > 1.0f)
    {
        JsonData::Fail(justEvadePath + ".topRatio", "must be 0 to 1.");
    }
    return settings;
}
