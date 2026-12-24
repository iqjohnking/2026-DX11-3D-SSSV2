#include "Camera/GameplayCameraSettingsLoader.h"

#include <cstddef>
#include <exception>
#include <iterator>

#include "Camera/GameplayCameraSettings.h"
#include "Core/EnumTable.h"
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

    // 遮蔽物の種類と JSON の鍵。
    struct OcclusionGroupKey
    {
        CameraOcclusionGroup Group;
        const char* Key;
    };
    constexpr OcclusionGroupKey kOcclusionGroupKeys[] =
    {
        {CameraOcclusionGroup::Ground, "ground"},
        {CameraOcclusionGroup::Terrain, "terrain"},
        {CameraOcclusionGroup::Enemy, "enemy"},
    };
    static_assert(std::size(kOcclusionGroupKeys) == static_cast<std::size_t>(CameraOcclusionGroup::Count), "kOcclusionGroupKeys must list every CameraOcclusionGroup.");
    static_assert(EnumTable::HasUniqueValues(kOcclusionGroupKeys, &OcclusionGroupKey::Group), "kOcclusionGroupKeys must not repeat a CameraOcclusionGroup.");

    CameraOcclusionSettings DecodeOcclusion(const Json& document, const std::string& path)
    {
        const Json& occlusion = JsonData::Object(document, "occlusion", path);
        const std::string occlusionContext = path + ".occlusion";
        JsonData::CheckKeys(occlusion, {"ground", "terrain", "enemy"}, true, occlusionContext);
        CameraOcclusionSettings settings;
        for (const auto& [group, key] : kOcclusionGroupKeys)
        {
            const Json& value = JsonData::Object(occlusion, key, occlusionContext);
            const std::string context = occlusionContext + "." + key;
            JsonData::CheckKeys(value, {"opacity", "fadeRatePerSecond", "restoreRatePerSecond"}, true, context);
            CameraOcclusionSettings::Profile& profile = settings.Get(group);
            JsonData::Read(value, "opacity", profile.Opacity, context);
            if (profile.Opacity < 0.0f || profile.Opacity > 1.0f)
            {
                JsonData::Fail(context + ".opacity", "must be between 0 and 1.");
            }
            JsonData::ReadPositive(value, "fadeRatePerSecond", profile.FadeRatePerSecond, context);
            JsonData::ReadPositive(value, "restoreRatePerSecond", profile.RestoreRatePerSecond, context);
        }
        settings.IsEnabled = true;
        return settings;
    }

    CameraAutoTurnSettings DecodeAutoTurn(const Json& document, const std::string& path)
    {
        const Json& value = JsonData::Object(document, "autoTurn", path);
        const std::string context = path + ".autoTurn";
        JsonData::CheckKeys(value, {"yawSpeedDegrees", "resumeDelaySeconds", "manualMouseDegrees", "manualStickAmount"}, true, context);
        CameraAutoTurnSettings settings;
        JsonData::ReadNonNegative(value, "yawSpeedDegrees", settings.YawSpeedDegrees, context);
        constexpr float kMaxYawSpeedDegrees = 360.0f;
        if (settings.YawSpeedDegrees > kMaxYawSpeedDegrees)
        {
            JsonData::Fail(context + ".yawSpeedDegrees", "must be 360 degrees per second or less.");
        }
        JsonData::ReadNonNegative(value, "resumeDelaySeconds", settings.ResumeDelaySeconds, context);
        JsonData::ReadNonNegative(value, "manualMouseDegrees", settings.ManualMouseDegrees, context);
        JsonData::ReadPositive(value, "manualStickAmount", settings.ManualStickAmount, context);
        if (settings.ManualStickAmount > 1.0f)
        {
            JsonData::Fail(context + ".manualStickAmount", "must be 1 or less.");
        }
        return settings;
    }
}

bool GameplayCameraSettingsLoader::Load(GameplayCameraSettings& outSettings, std::string& message)
{
    try
    {
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, kPath);
        JsonData::CheckKeys(document, {"formatVersion", "hitShake", "occlusion", "autoTurn"}, true, kPath);
        const GameplayCameraSettings settings{DecodeHitShake(document, kPath), DecodeOcclusion(document, kPath),
            DecodeAutoTurn(document, kPath)};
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
        // 中身は全て書き直す。旧形式の鍵が残って検査に落ちないようにする。
        nlohmann::ordered_json& occlusion = document["occlusion"];
        occlusion = nlohmann::ordered_json::object();
        for (const OcclusionGroupKey& entry : kOcclusionGroupKeys)
        {
            const CameraOcclusionSettings::Profile& profile = settings.Occlusion.Get(entry.Group);
            nlohmann::ordered_json& group = occlusion[entry.Key];
            group["opacity"] = JsonData::Number(profile.Opacity);
            group["fadeRatePerSecond"] = JsonData::Number(profile.FadeRatePerSecond);
            group["restoreRatePerSecond"] = JsonData::Number(profile.RestoreRatePerSecond);
        }
        const auto writeProfile = [](nlohmann::ordered_json& object, const CameraShakeSettings::Profile& profile)
        {
            object["amplitudeDegrees"] = JsonData::Number(profile.AmplitudeDegrees);
            object["durationSeconds"] = JsonData::Number(profile.DurationSeconds);
            object["cycles"] = JsonData::Number(profile.Cycles);
        };
        writeProfile(document["hitShake"]["medium"], settings.HitShake.Medium);
        writeProfile(document["hitShake"]["heavy"], settings.HitShake.Heavy);
        document["autoTurn"]["yawSpeedDegrees"] = JsonData::Number(settings.AutoTurn.YawSpeedDegrees);
        document["autoTurn"]["resumeDelaySeconds"] = JsonData::Number(settings.AutoTurn.ResumeDelaySeconds);
        document["autoTurn"]["manualMouseDegrees"] = JsonData::Number(settings.AutoTurn.ManualMouseDegrees);
        document["autoTurn"]["manualStickAmount"] = JsonData::Number(settings.AutoTurn.ManualStickAmount);
        const Json checked = document;
        DecodeHitShake(checked, kPath);
        DecodeOcclusion(checked, kPath);
        DecodeAutoTurn(checked, kPath);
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
