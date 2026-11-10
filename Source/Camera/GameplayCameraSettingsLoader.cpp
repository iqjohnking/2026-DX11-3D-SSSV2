#include "Camera/GameplayCameraSettingsLoader.h"

#include <exception>

#include "Camera/GameplayCameraSettings.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    CameraShakeSettings::Profile DecodeCameraShakeProfile(const Json& shake, const char* key, const std::string& context)
    {
        const Json& value = JsonData::Object(shake, key, context);
        const std::string profileContext = context + "." + key;
        JsonData::CheckKeys(value, {"amplitudeDegrees", "durationSeconds", "cycles"}, true, profileContext);
        CameraShakeSettings::Profile profile;
        JsonData::ReadNonNegative(value, "amplitudeDegrees", profile.AmplitudeDegrees, profileContext);
        constexpr float kMaxAmplitudeDegrees = 45.0f;
        if (profile.AmplitudeDegrees > kMaxAmplitudeDegrees)
        {
            JsonData::Fail(profileContext + ".amplitudeDegrees", "must be 45 degrees or less.");
        }
        JsonData::ReadNonNegative(value, "durationSeconds", profile.DurationSeconds, profileContext);
        JsonData::ReadPositive(value, "cycles", profile.Cycles, profileContext);
        return profile;
    }

    CameraShakeSettings DecodeHitShake(const Json& document, const std::string& path)
    {
        const Json& shake = JsonData::Object(document, "hitShake", path);
        const std::string context = path + ".hitShake";
        JsonData::CheckKeys(shake, {"medium", "heavy"}, true, context);
        return {DecodeCameraShakeProfile(shake, "medium", context), DecodeCameraShakeProfile(shake, "heavy", context)};
    }

    CameraOcclusionSettings DecodeOcclusion(const Json& document, const std::string& path)
    {
        const Json& value = JsonData::Object(document, "occlusion", path);
        const std::string context = path + ".occlusion";
        JsonData::CheckKeys(value, {"opacity", "fadeRatePerSecond", "restoreRatePerSecond"}, true, context);
        CameraOcclusionSettings settings;
        JsonData::Read(value, "opacity", settings.Opacity, context);
        if (settings.Opacity < 0.0f || settings.Opacity > 1.0f)
        {
            JsonData::Fail(context + ".opacity", "must be between 0 and 1.");
        }
        JsonData::ReadPositive(value, "fadeRatePerSecond", settings.FadeRatePerSecond, context);
        JsonData::ReadPositive(value, "restoreRatePerSecond", settings.RestoreRatePerSecond, context);
        settings.IsEnabled = true;
        return settings;
    }
}

bool GameplayCameraSettingsLoader::Load(GameplayCameraSettings& outSettings, std::string& message)
{
    try
    {
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, kPath);
        JsonData::CheckKeys(document, {"formatVersion", "hitShake", "occlusion"}, true, kPath);
        const GameplayCameraSettings settings{DecodeHitShake(document, kPath), DecodeOcclusion(document, kPath)};
        outSettings = settings;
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
bool GameplayCameraSettingsLoader::Save(const GameplayCameraSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        nlohmann::ordered_json& occlusion = document["occlusion"];
        occlusion["opacity"] = JsonData::Number(settings.Occlusion.Opacity);
        occlusion["fadeRatePerSecond"] = JsonData::Number(settings.Occlusion.FadeRatePerSecond);
        occlusion["restoreRatePerSecond"] = JsonData::Number(settings.Occlusion.RestoreRatePerSecond);
        const auto writeProfile = [](nlohmann::ordered_json& object, const CameraShakeSettings::Profile& profile)
        {
            object["amplitudeDegrees"] = JsonData::Number(profile.AmplitudeDegrees);
            object["durationSeconds"] = JsonData::Number(profile.DurationSeconds);
            object["cycles"] = JsonData::Number(profile.Cycles);
        };
        writeProfile(document["hitShake"]["medium"], settings.HitShake.Medium);
        writeProfile(document["hitShake"]["heavy"], settings.HitShake.Heavy);
        const Json checked = document;
        DecodeHitShake(checked, kPath);
        DecodeOcclusion(checked, kPath);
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
