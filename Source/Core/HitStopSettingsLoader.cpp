#include "Core/HitStopSettingsLoader.h"

#include <exception>

#include "Core/HitStop.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;
    constexpr float kMaxSeconds = 0.5f;
    constexpr std::initializer_list<const char*> kKeys = {"formatVersion", "lightHitStopSeconds", "mediumHitStopSeconds",
        "heavyHitStopSeconds", "killHitStopSeconds", "isEnemyHitEnabled", "isPlayerHitEnabled"};

    void ReadSeconds(const Json& document, const char* key, float& value)
    {
        JsonData::ReadNonNegative(document, key, value, HitStopSettingsLoader::kPath);
        if (value > kMaxSeconds)
        {
            JsonData::Fail(std::string(HitStopSettingsLoader::kPath) + "." + key, "must be 0.5 seconds or less.");
        }
    }

    HitStopSettings Decode(const Json& document)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, HitStopSettingsLoader::kPath);
        JsonData::CheckKeys(document, kKeys, true, HitStopSettingsLoader::kPath);
        HitStopSettings settings;
        ReadSeconds(document, "lightHitStopSeconds", settings.LightHitStopSeconds);
        ReadSeconds(document, "mediumHitStopSeconds", settings.MediumHitStopSeconds);
        ReadSeconds(document, "heavyHitStopSeconds", settings.HeavyHitStopSeconds);
        ReadSeconds(document, "killHitStopSeconds", settings.KillHitStopSeconds);
        JsonData::Read(document, "isEnemyHitEnabled", settings.IsEnemyHitEnabled, HitStopSettingsLoader::kPath);
        JsonData::Read(document, "isPlayerHitEnabled", settings.IsPlayerHitEnabled, HitStopSettingsLoader::kPath);
        return settings;
    }
}

bool HitStopSettingsLoader::Load(HitStopSettings& outSettings, std::string& message)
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
bool HitStopSettingsLoader::Save(const HitStopSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        document["lightHitStopSeconds"] = JsonData::Number(settings.LightHitStopSeconds);
        document["mediumHitStopSeconds"] = JsonData::Number(settings.MediumHitStopSeconds);
        document["heavyHitStopSeconds"] = JsonData::Number(settings.HeavyHitStopSeconds);
        document["killHitStopSeconds"] = JsonData::Number(settings.KillHitStopSeconds);
        document["isEnemyHitEnabled"] = settings.IsEnemyHitEnabled;
        document["isPlayerHitEnabled"] = settings.IsPlayerHitEnabled;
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
