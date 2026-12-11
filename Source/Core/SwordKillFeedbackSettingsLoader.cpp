#include "Core/SwordKillFeedbackSettingsLoader.h"

#include <exception>

#include "Core/SwordKillFeedback.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;
    constexpr std::initializer_list<const char*> kKeys = {"formatVersion", "blurSeconds", "blurStrength",
        "shakeDegrees", "shakeSeconds", "shakeCycles"};

    void ReadRange(const Json& document, const char* key, float& value, float max)
    {
        JsonData::ReadNonNegative(document, key, value, SwordKillFeedbackSettingsLoader::kPath);
        if (value > max)
        {
            JsonData::Fail(std::string(SwordKillFeedbackSettingsLoader::kPath) + "." + key, "must be " + std::to_string(max) + " or less.");
        }
    }

    SwordKillFeedbackSettings Decode(const Json& document)
    {
        const std::string path = SwordKillFeedbackSettingsLoader::kPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, path);
        JsonData::CheckKeys(document, kKeys, true, path);
        SwordKillFeedbackSettings settings;
        ReadRange(document, "blurSeconds", settings.BlurSeconds, 3.0f);
        ReadRange(document, "blurStrength", settings.BlurStrength, 0.5f);
        ReadRange(document, "shakeDegrees", settings.ShakeDegrees, 10.0f);
        ReadRange(document, "shakeSeconds", settings.ShakeSeconds, 3.0f);
        ReadRange(document, "shakeCycles", settings.ShakeCycles, 20.0f);
        return settings;
    }
}

bool SwordKillFeedbackSettingsLoader::Load(SwordKillFeedbackSettings& outSettings, std::string& message)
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
bool SwordKillFeedbackSettingsLoader::Save(const SwordKillFeedbackSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        document["blurSeconds"] = JsonData::Number(settings.BlurSeconds);
        document["blurStrength"] = JsonData::Number(settings.BlurStrength);
        document["shakeDegrees"] = JsonData::Number(settings.ShakeDegrees);
        document["shakeSeconds"] = JsonData::Number(settings.ShakeSeconds);
        document["shakeCycles"] = JsonData::Number(settings.ShakeCycles);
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
