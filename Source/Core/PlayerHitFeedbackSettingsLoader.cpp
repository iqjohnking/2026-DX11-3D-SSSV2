#include "Core/PlayerHitFeedbackSettingsLoader.h"

#include <exception>

#include "Core/PlayerHitFeedback.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;
    constexpr std::initializer_list<const char*> kKeys = {"formatVersion", "invincibleSeconds", "effectSeconds", "tearStrength",
        "rgbSplit", "hudShakePixels", "lightHudShakePixels", "deathStopSeconds", "deathFieldOfViewScale"};

    void ReadRange(const Json& document, const char* key, float& value, float max)
    {
        JsonData::ReadNonNegative(document, key, value, PlayerHitFeedbackSettingsLoader::kPath);
        if (value > max)
        {
            JsonData::Fail(std::string(PlayerHitFeedbackSettingsLoader::kPath) + "." + key, "must be " + std::to_string(max) + " or less.");
        }
    }

    PlayerHitFeedbackSettings Decode(const Json& document)
    {
        const std::string path = PlayerHitFeedbackSettingsLoader::kPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, path);
        JsonData::CheckKeys(document, kKeys, true, path);
        PlayerHitFeedbackSettings settings;
        ReadRange(document, "invincibleSeconds", settings.InvincibleSeconds, 5.0f);
        JsonData::ReadPositive(document, "effectSeconds", settings.EffectSeconds, path);
        if (settings.EffectSeconds > 3.0f) JsonData::Fail(path + ".effectSeconds", "must be 3 or less.");
        ReadRange(document, "tearStrength", settings.TearStrength, 0.3f);
        ReadRange(document, "rgbSplit", settings.RgbSplit, 0.05f);
        ReadRange(document, "hudShakePixels", settings.HudShakePixels, 100.0f);
        ReadRange(document, "lightHudShakePixels", settings.LightHudShakePixels, 100.0f);
        ReadRange(document, "deathStopSeconds", settings.DeathStopSeconds, 3.0f);
        JsonData::ReadPositive(document, "deathFieldOfViewScale", settings.DeathFieldOfViewScale, path);
        if (settings.DeathFieldOfViewScale > 1.0f) JsonData::Fail(path + ".deathFieldOfViewScale", "must be 1 or less.");
        return settings;
    }
}

bool PlayerHitFeedbackSettingsLoader::Load(PlayerHitFeedbackSettings& outSettings, std::string& message)
{
    try
    {
        outSettings = Decode(JsonData::LoadAsset(kPath));
        message = std::string("Loaded ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

#if defined(_DEBUG)
bool PlayerHitFeedbackSettingsLoader::Save(const PlayerHitFeedbackSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        document["invincibleSeconds"] = JsonData::Number(settings.InvincibleSeconds);
        document["effectSeconds"] = JsonData::Number(settings.EffectSeconds);
        document["tearStrength"] = JsonData::Number(settings.TearStrength);
        document["rgbSplit"] = JsonData::Number(settings.RgbSplit);
        document["hudShakePixels"] = JsonData::Number(settings.HudShakePixels);
        document["lightHudShakePixels"] = JsonData::Number(settings.LightHudShakePixels);
        document["deathStopSeconds"] = JsonData::Number(settings.DeathStopSeconds);
        document["deathFieldOfViewScale"] = JsonData::Number(settings.DeathFieldOfViewScale);
        Decode(Json(document));
        JsonFile::Save(path, document);
        message = std::string("Saved ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
#endif
