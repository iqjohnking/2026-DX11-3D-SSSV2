#include "Graphics/Bullets/BulletStyleLoader.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    void ReadBlendMode(const Json& object, BulletBlendMode& mode, const std::string& context)
    {
        if (!object.contains("blendMode")) return;

        std::string name;
        JsonData::Read(object, "blendMode", name, context);
        if (name == "opaque")
        {
            mode = BulletBlendMode::Opaque;
        }
        else if (name == "additive")
        {
            mode = BulletBlendMode::IsAdditive;
        }
        else if (name == "alpha")
        {
            mode = BulletBlendMode::Alpha;
        }
        else
        {
            JsonData::Fail(context + ".blendMode", "must be opaque, additive or alpha.");
        }
    }

    void ReadStyle(const Json& object, BulletStyleSettings& style, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"geometry", "blendMode", "coreColor", "rimColor", "rimPower", "opacity", "noiseColor",
            "noiseScale", "noiseSpeed", "noiseContrast", "highlightColor", "highlightPower", "highlightDirection",
            "shading", "hitEffect"}, isAllRequired, context);
        if (object.contains("geometry"))
        {
            std::string geometry;
            JsonData::Read(object, "geometry", geometry, context);
            if (geometry != "orb" && geometry != "sphere")
            {
                JsonData::Fail(context + ".geometry", "must be orb or sphere.");
            }
            style.IsSphereModel = geometry == "sphere";
        }
        ReadBlendMode(object, style.BlendMode, context);
        JsonData::Read(object, "coreColor", style.CoreColor, context);
        JsonData::Read(object, "rimColor", style.RimColor, context);
        JsonData::Read(object, "rimPower", style.RimPower, context);
        JsonData::Read(object, "opacity", style.Opacity, context);
        JsonData::Read(object, "noiseColor", style.NoiseColor, context);
        JsonData::Read(object, "noiseScale", style.NoiseScale, context);
        JsonData::Read(object, "noiseSpeed", style.NoiseSpeed, context);
        JsonData::Read(object, "noiseContrast", style.NoiseContrast, context);
        JsonData::Read(object, "highlightColor", style.HighlightColor, context);
        JsonData::Read(object, "highlightPower", style.HighlightPower, context);
        JsonData::Read(object, "highlightDirection", style.HighlightDirection, context);
        JsonData::Read(object, "shading", style.Shading, context);
        JsonData::Read(object, "hitEffect", style.HitEffect, context);
    }

    void Validate(const BulletStyleSettings& style, const std::string& context)
    {
        if (style.IsSphereModel && style.BlendMode != BulletBlendMode::Opaque)
        {
            JsonData::Fail(context + ".blendMode", "sphere geometry requires opaque.");
        }
        if (JsonData::HasNegativeComponent(style.CoreColor) || JsonData::HasNegativeComponent(style.RimColor) || JsonData::HasNegativeComponent(style.NoiseColor) ||
            JsonData::HasNegativeComponent(style.HighlightColor))
        {
            JsonData::Fail(context, "colors must not be negative.");
        }
        if (style.RimPower <= 0.0f || style.NoiseContrast <= 0.0f || style.HighlightPower <= 0.0f)
        {
            JsonData::Fail(context, "rimPower, noiseContrast and highlightPower must be positive.");
        }
        if (style.Opacity < 0.0f || style.Opacity > 1.0f)
        {
            JsonData::Fail(context + ".opacity", "must be 0 to 1.");
        }
        if (style.Shading < 0.0f || style.Shading > 1.0f)
        {
            JsonData::Fail(context + ".shading", "must be 0 to 1.");
        }
        if (style.NoiseScale <= 0.0f)
        {
            JsonData::Fail(context + ".noiseScale", "must be positive.");
        }
        if (style.HighlightDirection.LengthSquared() <= 1.0e-6f)
        {
            JsonData::Fail(context + ".highlightDirection", "must not be zero.");
        }
    }
}

bool BulletStyleLoader::Load(std::vector<BulletStyleSettings>& outStyles, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "styles"}, true, context);
        BulletStyleSettings defaults;
        Json defaultValues = JsonData::Object(document, "defaults", context);
        // 初版の設定には geometry がなく、全て板状の光弾だった。
        if (!defaultValues.contains("geometry"))
        {
            defaultValues["geometry"] = "orb";
        }
        ReadStyle(defaultValues, defaults, true, context + ".defaults");
        const Json& styles = JsonData::Object(document, "styles", context);
        const std::string stylesContext = context + ".styles";
        if (styles.empty() || styles.size() > kMaxBulletStyles)
        {
            JsonData::Fail(stylesContext, "must have 1 to " + std::to_string(kMaxBulletStyles) + " styles.");
        }
        std::vector<BulletStyleSettings> result;
        result.reserve(styles.size());
        for (const auto& [name, value] : styles.items())
        {
            const std::string styleContext = stylesContext + "." + name;
            JsonData::RequireObject(value, styleContext);
            BulletStyleSettings style = defaults;
            style.Name = name;
            ReadStyle(value, style, false, styleContext);
            Validate(style, styleContext);
            result.push_back(std::move(style));
        }
        outStyles = std::move(result);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
bool BulletStyleLoader::Save(const std::vector<BulletStyleSettings>& styles, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        auto& defaults = document["defaults"];
        if (!defaults.contains("geometry"))
        {
            defaults["geometry"] = "orb";
        }
        constexpr const char* blendModes[] = {"opaque", "additive", "alpha"};
        for (const BulletStyleSettings& style : styles)
        {
            Validate(style, std::string(kPath) + ".styles." + style.Name);
            nlohmann::ordered_json& entry = document["styles"][style.Name];
            JsonData::WriteDiff(entry, defaults, "geometry", style.IsSphereModel ? "sphere" : "orb");
            JsonData::WriteDiff(entry, defaults, "blendMode", blendModes[static_cast<int>(style.BlendMode)]);
            JsonData::WriteDiff(entry, defaults, "coreColor", JsonData::Numbers(style.CoreColor));
            JsonData::WriteDiff(entry, defaults, "rimColor", JsonData::Numbers(style.RimColor));
            JsonData::WriteDiff(entry, defaults, "rimPower", JsonData::Number(style.RimPower));
            JsonData::WriteDiff(entry, defaults, "opacity", JsonData::Number(style.Opacity));
            JsonData::WriteDiff(entry, defaults, "noiseColor", JsonData::Numbers(style.NoiseColor));
            JsonData::WriteDiff(entry, defaults, "noiseScale", JsonData::Number(style.NoiseScale));
            JsonData::WriteDiff(entry, defaults, "noiseSpeed", JsonData::Number(style.NoiseSpeed));
            JsonData::WriteDiff(entry, defaults, "noiseContrast", JsonData::Number(style.NoiseContrast));
            JsonData::WriteDiff(entry, defaults, "highlightColor", JsonData::Numbers(style.HighlightColor));
            JsonData::WriteDiff(entry, defaults, "highlightPower", JsonData::Number(style.HighlightPower));
            JsonData::WriteDiff(entry, defaults, "highlightDirection", JsonData::Numbers(style.HighlightDirection));
            JsonData::WriteDiff(entry, defaults, "shading", JsonData::Number(style.Shading));
            JsonData::WriteDiff(entry, defaults, "hitEffect", style.HitEffect);
        }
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
