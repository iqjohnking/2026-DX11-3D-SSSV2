#include "Core/HitVibrationSettingsLoader.h"

#include <exception>

#include "Core/HitVibration.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    using Profile = HitVibrationSettings::Profile;
    constexpr int kFormatVersion = 1;
    constexpr std::initializer_list<const char*> kKeys = {"formatVersion", "light", "medium", "heavy", "kill", "playerHit"};
    constexpr std::initializer_list<const char*> kProfileKeys = {"lowFrequency", "highFrequency", "seconds"};

    // モーターの強さも秒数も 0～1 に収める。
    void ReadRatio(const Json& object, const char* key, float& value, const std::string& context)
    {
        JsonData::ReadNonNegative(object, key, value, context);
        if (value > 1.0f)
        {
            JsonData::Fail(context + "." + key, "must be 1 or less.");
        }
    }

    Profile DecodeProfile(const Json& document, const char* key)
    {
        const std::string path = HitVibrationSettingsLoader::kPath;
        const Json& object = JsonData::Object(document, key, path);
        const std::string context = path + "." + key;
        JsonData::CheckKeys(object, kProfileKeys, true, context);
        Profile profile;
        ReadRatio(object, "lowFrequency", profile.LowFrequency, context);
        ReadRatio(object, "highFrequency", profile.HighFrequency, context);
        ReadRatio(object, "seconds", profile.Seconds, context);
        return profile;
    }

    HitVibrationSettings Decode(const Json& document)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, HitVibrationSettingsLoader::kPath);
        JsonData::CheckKeys(document, kKeys, true, HitVibrationSettingsLoader::kPath);
        HitVibrationSettings settings;
        settings.Light = DecodeProfile(document, "light");
        settings.Medium = DecodeProfile(document, "medium");
        settings.Heavy = DecodeProfile(document, "heavy");
        settings.Kill = DecodeProfile(document, "kill");
        settings.PlayerHit = DecodeProfile(document, "playerHit");
        return settings;
    }

#if defined(_DEBUG)
    void EncodeProfile(nlohmann::ordered_json& document, const char* key, const Profile& profile)
    {
        nlohmann::ordered_json& object = document[key];
        object["lowFrequency"] = JsonData::Number(profile.LowFrequency);
        object["highFrequency"] = JsonData::Number(profile.HighFrequency);
        object["seconds"] = JsonData::Number(profile.Seconds);
    }
#endif
}

bool HitVibrationSettingsLoader::Load(HitVibrationSettings& outSettings, std::string& message)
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
bool HitVibrationSettingsLoader::Save(const HitVibrationSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        EncodeProfile(document, "light", settings.Light);
        EncodeProfile(document, "medium", settings.Medium);
        EncodeProfile(document, "heavy", settings.Heavy);
        EncodeProfile(document, "kill", settings.Kill);
        EncodeProfile(document, "playerHit", settings.PlayerHit);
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
