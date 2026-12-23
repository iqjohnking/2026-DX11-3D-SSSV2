#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    void ReadStyle(const Json& object, LucianSwordTrailSettings& style, bool isAllRequired, const std::string& context)
    {
        constexpr const char* kKeys[] = {"texture", "blend", "startColor", "endColor", "intensity", "startDelaySeconds", "lifetimeSeconds",
            "bladeStartRatio", "tailNarrowing", "subdivisions", "maxPoints", "breakDistance", "distortionPixels", "brightnessGain"};
        JsonData::CheckKeys(object, kKeys, false, context);
        JsonData::Read(object, "texture", style.TexturePath, context);
        JsonData::ReadEnum(object, "blend", style.Blend, {
            {"Alpha", LucianSwordTrailBlend::Alpha},
            {"Additive", LucianSwordTrailBlend::Additive},
            {"Refraction", LucianSwordTrailBlend::Refraction}}, context);
        if (isAllRequired)
        {
            for (const char* key : kKeys)
            {
                const std::string_view name = key;
                const bool isRefractionKey = name == "distortionPixels" || name == "brightnessGain";
                if ((!isRefractionKey || style.Blend == LucianSwordTrailBlend::Refraction) && !object.contains(key))
                {
                    JsonData::Fail(context + "." + key, "required key is missing.");
                }
            }
        }
        JsonData::ReadColor01(object, "startColor", style.StartColor, context);
        JsonData::ReadColor01(object, "endColor", style.EndColor, context);
        JsonData::ReadNonNegative(object, "intensity", style.Intensity, context);
        JsonData::ReadNonNegative(object, "distortionPixels", style.DistortionPixels, context);
        JsonData::ReadNonNegative(object, "brightnessGain", style.BrightnessGain, context);
        JsonData::ReadNonNegative(object, "startDelaySeconds", style.StartDelaySeconds, context);
        JsonData::ReadPositive(object, "lifetimeSeconds", style.LifetimeSeconds, context);
        JsonData::Read(object, "bladeStartRatio", style.BladeStartRatio, context);
        JsonData::Read(object, "tailNarrowing", style.TailNarrowing, context);
        JsonData::Read(object, "subdivisions", style.Subdivisions, context);
        JsonData::Read(object, "maxPoints", style.MaxPoints, context);
        JsonData::ReadPositive(object, "breakDistance", style.BreakDistance, context);
    }

    void Validate(const LucianSwordTrailSettings& style, const std::string& context)
    {
        if (style.TexturePath.empty())
        {
            JsonData::Fail(context + ".texture", "must not be empty.");
        }
        if (style.BladeStartRatio < 0.0f || style.BladeStartRatio > 1.0f)
        {
            JsonData::Fail(context + ".bladeStartRatio", "must be 0 to 1.");
        }
        if (style.TailNarrowing < 0.0f || style.TailNarrowing > 1.0f)
        {
            JsonData::Fail(context + ".tailNarrowing", "must be 0 to 1.");
        }
        if (style.Subdivisions < 0)
        {
            JsonData::Fail(context + ".subdivisions", "must not be negative.");
        }
        if (style.MaxPoints < 2)
        {
            JsonData::Fail(context + ".maxPoints", "must be at least 2.");
        }
    }

    LucianSwordTrailStyleSet DecodeStyles(const Json& document)
    {
        const std::string context = LucianSwordTrailLoader::kPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "styles"}, true, context);
        LucianSwordTrailSettings defaults;
        const std::string defaultsContext = context + ".defaults";
        ReadStyle(JsonData::Object(document, "defaults", context), defaults, true, defaultsContext);
        Validate(defaults, defaultsContext);
        const Json& styles = JsonData::Object(document, "styles", context);
        const std::string stylesContext = context + ".styles";
        LucianSwordTrailStyleSet result;
        const auto addStyle = [&](const std::string& name)
        {
            const std::string styleContext = stylesContext + "." + name;
            LucianSwordTrailSettings style = defaults;
            style.Name = name;
            ReadStyle(JsonData::Object(styles, name.c_str(), stylesContext), style, false, styleContext);
            Validate(style, styleContext);
            result.Styles.push_back(std::move(style));
        };
        // 強度ごとの三つは必須。残りは、Actionが名前で指定する軌跡。
        for (const char* name : LucianSwordTrailStyleSet::kStrengthNames)
        {
            addStyle(name);
        }
        for (const auto& [name, value] : styles.items())
        {
            if (!result.Find(name))
            {
                addStyle(name);
            }
        }
        return result;
    }
}

bool LucianSwordTrailLoader::Load(LucianSwordTrailStyleSet& outStyles, std::string& error)
{
    error.clear();
    try
    {
        outStyles = DecodeStyles(JsonData::LoadAsset(kPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
bool LucianSwordTrailLoader::SaveRefraction(const LucianSwordTrailStyleSet& styles, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        const LucianSwordTrailStyleSet savedStyles = DecodeStyles(document);
        const nlohmann::ordered_json& defaults = document.at("defaults");
        nlohmann::ordered_json& entries = document.at("styles");
        for (const LucianSwordTrailSettings& edited : styles.Styles)
        {
            // 起動後にファイルから消された軌跡は、書き戻さない。
            const LucianSwordTrailSettings* saved = savedStyles.Find(edited.Name);
            if (!saved || edited.Blend != LucianSwordTrailBlend::Refraction || saved->Blend != LucianSwordTrailBlend::Refraction) continue;

            nlohmann::ordered_json& entry = entries.at(edited.Name);
            if (edited.DistortionPixels != saved->DistortionPixels)
            {
                JsonData::WriteDiff(entry, defaults, "distortionPixels", JsonData::Number(edited.DistortionPixels));
            }
            if (edited.BrightnessGain != saved->BrightnessGain)
            {
                JsonData::WriteDiff(entry, defaults, "brightnessGain", JsonData::Number(edited.BrightnessGain));
            }
        }
        DecodeStyles(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
