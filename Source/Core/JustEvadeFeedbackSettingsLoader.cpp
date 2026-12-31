#include "Core/JustEvadeFeedbackSettingsLoader.h"

#include <exception>

#include "Core/JustEvadeFeedback.h"
#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;
    constexpr std::initializer_list<const char*> kKeys = {"formatVersion", "blurFadeSeconds", "blurStrength", "rippleSeconds", "rippleRadius", "rippleWidth", "rippleStrength",
        "warpHitStopSeconds", "counterBlurOutSeconds"};

    void ReadRange(const Json& document, const char* key, float& value, float max)
    {
        JsonData::ReadNonNegative(document, key, value, JustEvadeFeedbackSettingsLoader::kPath);
        if (value > max)
        {
            JsonData::Fail(std::string(JustEvadeFeedbackSettingsLoader::kPath) + "." + key, "must be " + std::to_string(max) + " or less.");
        }
    }

    JustEvadeFeedbackSettings Decode(const Json& document)
    {
        const std::string path = JustEvadeFeedbackSettingsLoader::kPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, path);
        JsonData::CheckKeys(document, kKeys, true, path);
        JustEvadeFeedbackSettings settings;
        ReadRange(document, "blurFadeSeconds", settings.BlurFadeSeconds, 3.0f);
        ReadRange(document, "blurStrength", settings.BlurStrength, 0.5f);
        ReadRange(document, "rippleSeconds", settings.RippleSeconds, 3.0f);
        ReadRange(document, "rippleRadius", settings.RippleRadius, 3.0f);
        ReadRange(document, "rippleWidth", settings.RippleWidth, 1.0f);
        ReadRange(document, "rippleStrength", settings.RippleStrength, 0.2f);
        ReadRange(document, "warpHitStopSeconds", settings.WarpHitStopSeconds, 0.5f);
        ReadRange(document, "counterBlurOutSeconds", settings.CounterBlurOutSeconds, 1.0f);
        return settings;
    }
}

bool JustEvadeFeedbackSettingsLoader::Load(JustEvadeFeedbackSettings& outSettings, std::string& message)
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
bool JustEvadeFeedbackSettingsLoader::Save(const JustEvadeFeedbackSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        document["blurFadeSeconds"] = JsonData::Number(settings.BlurFadeSeconds);
        document["blurStrength"] = JsonData::Number(settings.BlurStrength);
        document["rippleSeconds"] = JsonData::Number(settings.RippleSeconds);
        document["rippleRadius"] = JsonData::Number(settings.RippleRadius);
        document["rippleWidth"] = JsonData::Number(settings.RippleWidth);
        document["rippleStrength"] = JsonData::Number(settings.RippleStrength);
        document["warpHitStopSeconds"] = JsonData::Number(settings.WarpHitStopSeconds);
        document["counterBlurOutSeconds"] = JsonData::Number(settings.CounterBlurOutSeconds);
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
