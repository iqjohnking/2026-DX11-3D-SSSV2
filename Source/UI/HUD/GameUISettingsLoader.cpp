#include "UI/HUD/GameUISettingsLoader.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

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
    JsonData::CheckKeys(document, {"formatVersion", "referenceWidth", "referenceHeight", "lockOn", "health", "victory", "gameOver", "justEvade", "counterWarning", "cutsceneSkip", "droneCooldown", "minimap", "banners"}, true, path);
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

    const std::string warningPath = path + ".counterWarning";
    const nlohmann::json& warning = JsonData::Object(document, "counterWarning", path);
    JsonData::CheckKeys(warning, {"texture", "justEvadeColor", "justParryColor", "startLength", "thinThickness", "peakThickness",
        "outwardOffset", "opacity"}, false, warningPath);
    JsonData::Read(warning, "texture", settings.CounterWarning.Texture, warningPath);
    if (settings.CounterWarning.Texture.empty())
    {
        JsonData::Fail(warningPath + ".texture", "must not be empty.");
    }
    if (!warning.contains("justEvadeColor") || !warning.contains("justParryColor"))
    {
        JsonData::Fail(warningPath, "justEvadeColor and justParryColor are required.");
    }
    JsonData::ReadColor01(warning, "justEvadeColor", settings.CounterWarning.JustEvadeColor, warningPath);
    JsonData::ReadColor01(warning, "justParryColor", settings.CounterWarning.JustParryColor, warningPath);
    JsonData::ReadPositive(warning, "startLength", settings.CounterWarning.StartLength, warningPath);
    JsonData::ReadPositive(warning, "thinThickness", settings.CounterWarning.ThinThickness, warningPath);
    JsonData::ReadPositive(warning, "peakThickness", settings.CounterWarning.PeakThickness, warningPath);
    JsonData::ReadNonNegative(warning, "outwardOffset", settings.CounterWarning.OutwardOffset, warningPath);
    JsonData::ReadNonNegative(warning, "opacity", settings.CounterWarning.Opacity, warningPath);
    if (settings.CounterWarning.Opacity > 1.0f)
    {
        JsonData::Fail(warningPath + ".opacity", "must be 0 to 1.");
    }
    if (settings.CounterWarning.PeakThickness < settings.CounterWarning.ThinThickness)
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
    JsonData::CheckKeys(victory, {"fontSize", "topRatio", "confirmFontSize", "confirmTopRatio", "color"}, true, victoryPath);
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
    JsonData::CheckKeys(gameOver, {"fontSize", "topRatio", "itemFontSize", "itemTopRatio", "itemSpacingRatio", "color", "itemColor", "selectedItemColor"}, true, gameOverPath);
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
    const std::string skipPath = path + ".cutsceneSkip";
    const nlohmann::json& skip = JsonData::Object(document, "cutsceneSkip", path);
    JsonData::CheckKeys(skip, {"promptSeconds", "promptFadeSeconds",
        "right", "bottom", "iconSize", "fontSize", "textGap", "textColor", "ringRadius", "ringThickness",
        "ringColor", "ringEmptyOpacity", "crossTexture", "crossSize", "crossColor", "shakeSeconds", "shakeDistance", "shakeFrequency"},
        true, skipPath);
    CutsceneSkipUISettings& skipSettings = settings.CutsceneSkip;
    JsonData::ReadPositive(skip, "promptSeconds", skipSettings.PromptSeconds, skipPath);
    JsonData::ReadPositive(skip, "promptFadeSeconds", skipSettings.PromptFadeSeconds, skipPath);
    JsonData::ReadNonNegative(skip, "right", skipSettings.Right, skipPath);
    JsonData::ReadNonNegative(skip, "bottom", skipSettings.Bottom, skipPath);
    JsonData::ReadPositive(skip, "iconSize", skipSettings.IconSize, skipPath);
    JsonData::ReadPositive(skip, "fontSize", skipSettings.FontSize, skipPath);
    JsonData::ReadNonNegative(skip, "textGap", skipSettings.TextGap, skipPath);
    JsonData::ReadColor01(skip, "textColor", skipSettings.TextColor, skipPath);
    JsonData::ReadPositive(skip, "ringRadius", skipSettings.RingRadius, skipPath);
    JsonData::ReadPositive(skip, "ringThickness", skipSettings.RingThickness, skipPath);
    JsonData::ReadColor01(skip, "ringColor", skipSettings.RingColor, skipPath);
    JsonData::ReadNonNegative(skip, "ringEmptyOpacity", skipSettings.RingEmptyOpacity, skipPath);
    JsonData::Read(skip, "crossTexture", skipSettings.CrossTexture, skipPath);
    JsonData::ReadPositive(skip, "crossSize", skipSettings.CrossSize, skipPath);
    JsonData::ReadColor01(skip, "crossColor", skipSettings.CrossColor, skipPath);
    JsonData::ReadPositive(skip, "shakeSeconds", skipSettings.ShakeSeconds, skipPath);
    JsonData::ReadNonNegative(skip, "shakeDistance", skipSettings.ShakeDistance, skipPath);
    JsonData::ReadNonNegative(skip, "shakeFrequency", skipSettings.ShakeFrequency, skipPath);
    if (skipSettings.CrossTexture.empty())
    {
        JsonData::Fail(skipPath + ".crossTexture", "must not be empty.");
    }
    if (skipSettings.RingThickness > skipSettings.RingRadius)
    {
        JsonData::Fail(skipPath + ".ringThickness", "must not exceed ringRadius.");
    }
    if (skipSettings.RingEmptyOpacity > 1.0f)
    {
        JsonData::Fail(skipPath + ".ringEmptyOpacity", "must be 0 to 1.");
    }
    const std::string cooldownPath = path + ".droneCooldown";
    const nlohmann::json& cooldown = JsonData::Object(document, "droneCooldown", path);
    JsonData::CheckKeys(cooldown, {"dialTexture", "offsetRight", "offsetDown", "radius", "ringThickness", "ringColor", "fontSize", "textColor"}, true, cooldownPath);
    DroneCooldownUISettings& cooldownSettings = settings.DroneCooldown;
    JsonData::Read(cooldown, "dialTexture", cooldownSettings.DialTexture, cooldownPath);
    JsonData::Read(cooldown, "offsetRight", cooldownSettings.Offset.x, cooldownPath);
    JsonData::Read(cooldown, "offsetDown", cooldownSettings.Offset.y, cooldownPath);
    JsonData::ReadPositive(cooldown, "radius", cooldownSettings.Radius, cooldownPath);
    JsonData::ReadPositive(cooldown, "ringThickness", cooldownSettings.RingThickness, cooldownPath);
    JsonData::ReadColor01(cooldown, "ringColor", cooldownSettings.RingColor, cooldownPath);
    JsonData::ReadPositive(cooldown, "fontSize", cooldownSettings.FontSize, cooldownPath);
    JsonData::ReadColor01(cooldown, "textColor", cooldownSettings.TextColor, cooldownPath);
    if (cooldownSettings.DialTexture.empty())
    {
        JsonData::Fail(cooldownPath + ".dialTexture", "must not be empty.");
    }
    if (cooldownSettings.RingThickness > cooldownSettings.Radius)
    {
        JsonData::Fail(cooldownPath + ".ringThickness", "must not exceed radius.");
    }

    const std::string minimapPath = path + ".minimap";
    const nlohmann::json& minimap = JsonData::Object(document, "minimap", path);
    JsonData::CheckKeys(minimap, {"right", "bottom", "size", "worldRadius", "viewLength", "playerSize", "floorColor", "sandColor",
        "blockedColor", "wallColor", "lineColor", "viewColor", "frameColor", "playerColor"}, true, minimapPath);
    MinimapUISettings& minimapSettings = settings.Minimap;
    JsonData::ReadNonNegative(minimap, "right", minimapSettings.Right, minimapPath);
    JsonData::ReadNonNegative(minimap, "bottom", minimapSettings.Bottom, minimapPath);
    JsonData::ReadPositive(minimap, "size", minimapSettings.Size, minimapPath);
    JsonData::ReadPositive(minimap, "worldRadius", minimapSettings.WorldRadius, minimapPath);
    JsonData::ReadPositive(minimap, "viewLength", minimapSettings.ViewLength, minimapPath);
    JsonData::ReadPositive(minimap, "playerSize", minimapSettings.PlayerSize, minimapPath);
    JsonData::ReadColor01(minimap, "floorColor", minimapSettings.FloorColor, minimapPath);
    JsonData::ReadColor01(minimap, "sandColor", minimapSettings.SandColor, minimapPath);
    JsonData::ReadColor01(minimap, "blockedColor", minimapSettings.BlockedColor, minimapPath);
    JsonData::ReadColor01(minimap, "wallColor", minimapSettings.WallColor, minimapPath);
    JsonData::ReadColor01(minimap, "lineColor", minimapSettings.LineColor, minimapPath);
    JsonData::ReadColor01(minimap, "viewColor", minimapSettings.ViewColor, minimapPath);
    JsonData::ReadColor01(minimap, "frameColor", minimapSettings.FrameColor, minimapPath);
    JsonData::ReadColor01(minimap, "playerColor", minimapSettings.PlayerColor, minimapPath);
    if (minimapSettings.Right + minimapSettings.Size > settings.ReferenceWidth ||
        minimapSettings.Bottom + minimapSettings.Size > settings.ReferenceHeight)
    {
        JsonData::Fail(minimapPath, "right, bottom and size must fit the reference resolution.");
    }

    const nlohmann::json& banners = JsonData::Object(document, "banners", path);
    for (const auto& [name, banner] : banners.items())
    {
        const std::string bannerPath = path + ".banners." + name;
        if (!banner.is_object()) JsonData::Fail(bannerPath, "must be an object.");
        BannerUISettings& out = settings.Banners[name];
        if (banner.contains("style"))
        {
            JsonData::ReadEnum(banner, "style", out.Type, {{"slide", BannerUISettings::Style::Slide}, {"burst", BannerUISettings::Style::Burst}}, bannerPath);
        }
        std::vector<const char*> keys{"style", "letters", "letterHeight", "letterSpacing", "centerRatio", "holdSeconds", "bandColor", "bandHeightRatio"};
        if (out.Type == BannerUISettings::Style::Burst)
        {
            keys.insert(keys.end(), {"fadeSeconds", "echoCount", "echoInterval", "echoSeconds", "echoScale", "echoAlpha"});
        }
        else
        {
            keys.insert(keys.end(), {"enterSeconds", "letterDelay", "enterDistance", "enterSpread", "exitSeconds", "exitDistance",
                "bandFadeSeconds", "bandLingerSeconds", "noiseColor", "noiseCount", "noiseSeconds", "noiseRate",
                "noiseThickness", "noiseMinLength", "noiseMaxLength"});
        }
        JsonData::CheckKeys(banner, keys, false, bannerPath);
        for (const char* key : keys)
        {
            if (std::string_view(key) != "style" && !banner.contains(key)) JsonData::Fail(bannerPath + "." + key, "is required.");
        }
        const nlohmann::json& letters = banner.at("letters");
        if (!letters.is_array() || letters.empty()) JsonData::Fail(bannerPath + ".letters", "must be a non-empty array of texture paths.");
        for (const nlohmann::json& letter : letters)
        {
            if (!letter.is_string() || letter.get<std::string>().empty())
            {
                JsonData::Fail(bannerPath + ".letters", "must be a non-empty array of texture paths.");
            }
            out.Letters.push_back(letter.get<std::string>());
        }
        JsonData::ReadPositive(banner, "letterHeight", out.LetterHeight, bannerPath);
        JsonData::Read(banner, "letterSpacing", out.LetterSpacing, bannerPath);
        JsonData::ReadNonNegative(banner, "centerRatio", out.CenterRatio, bannerPath);
        JsonData::ReadNonNegative(banner, "holdSeconds", out.HoldSeconds, bannerPath);
        JsonData::ReadColor01(banner, "bandColor", out.BandColor, bannerPath);
        JsonData::ReadNonNegative(banner, "bandHeightRatio", out.BandHeightRatio, bannerPath);
        if (out.CenterRatio > 1.0f) JsonData::Fail(bannerPath + ".centerRatio", "must be 0 to 1.");
        if (out.BandHeightRatio > 1.0f) JsonData::Fail(bannerPath + ".bandHeightRatio", "must be 0 to 1.");
        if (out.Type == BannerUISettings::Style::Burst)
        {
            JsonData::ReadPositive(banner, "fadeSeconds", out.FadeSeconds, bannerPath);
            JsonData::Read(banner, "echoCount", out.EchoCount, bannerPath);
            JsonData::ReadNonNegative(banner, "echoInterval", out.EchoInterval, bannerPath);
            JsonData::ReadPositive(banner, "echoSeconds", out.EchoSeconds, bannerPath);
            JsonData::ReadPositive(banner, "echoScale", out.EchoScale, bannerPath);
            JsonData::ReadNonNegative(banner, "echoAlpha", out.EchoAlpha, bannerPath);
            if (out.EchoCount < 0 || out.EchoCount > 16) JsonData::Fail(bannerPath + ".echoCount", "must be 0 to 16.");
            if (out.EchoAlpha > 1.0f) JsonData::Fail(bannerPath + ".echoAlpha", "must be 0 to 1.");
            continue;
        }
        JsonData::ReadPositive(banner, "enterSeconds", out.EnterSeconds, bannerPath);
        JsonData::ReadNonNegative(banner, "letterDelay", out.LetterDelay, bannerPath);
        JsonData::ReadNonNegative(banner, "enterDistance", out.EnterDistance, bannerPath);
        JsonData::ReadNonNegative(banner, "enterSpread", out.EnterSpread, bannerPath);
        JsonData::ReadPositive(banner, "exitSeconds", out.ExitSeconds, bannerPath);
        JsonData::ReadNonNegative(banner, "exitDistance", out.ExitDistance, bannerPath);
        JsonData::ReadPositive(banner, "bandFadeSeconds", out.BandFadeSeconds, bannerPath);
        JsonData::ReadNonNegative(banner, "bandLingerSeconds", out.BandLingerSeconds, bannerPath);
        JsonData::ReadColor01(banner, "noiseColor", out.NoiseColor, bannerPath);
        JsonData::Read(banner, "noiseCount", out.NoiseCount, bannerPath);
        JsonData::ReadNonNegative(banner, "noiseSeconds", out.NoiseSeconds, bannerPath);
        JsonData::ReadPositive(banner, "noiseRate", out.NoiseRate, bannerPath);
        JsonData::ReadPositive(banner, "noiseThickness", out.NoiseThickness, bannerPath);
        JsonData::ReadPositive(banner, "noiseMinLength", out.NoiseMinLength, bannerPath);
        JsonData::ReadPositive(banner, "noiseMaxLength", out.NoiseMaxLength, bannerPath);
        if (out.NoiseCount < 0 || out.NoiseCount > 256) JsonData::Fail(bannerPath + ".noiseCount", "must be 0 to 256.");
        if (out.NoiseMaxLength < out.NoiseMinLength) JsonData::Fail(bannerPath + ".noiseMaxLength", "must be at least noiseMinLength.");
    }
    return settings;
}
