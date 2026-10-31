#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "File/JsonData.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    // 強度の名前と、LucianSwordTrailStyleSet 内の並びの対応。
    constexpr const char* kStyleNames[LucianSwordTrailStyleSet::kStyleCount] = {"Light", "Medium", "Heavy"};

    void ReadStyle(const Json& object, LucianSwordTrailSettings& style, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"texture", "blend", "startColor", "endColor", "intensity", "lifetimeSeconds",
            "bladeStartRatio", "subdivisions", "maxPoints", "breakDistance"}, isAllRequired, context);
        JsonData::Read(object, "texture", style.TexturePath, context);
        JsonData::ReadEnum(object, "blend", style.Blend, {
            {"Alpha", LucianSwordTrailBlend::Alpha},
            {"Additive", LucianSwordTrailBlend::Additive}}, context);
        JsonData::ReadColor01(object, "startColor", style.StartColor, context);
        JsonData::ReadColor01(object, "endColor", style.EndColor, context);
        JsonData::ReadNonNegative(object, "intensity", style.Intensity, context);
        JsonData::ReadPositive(object, "lifetimeSeconds", style.LifetimeSeconds, context);
        JsonData::Read(object, "bladeStartRatio", style.BladeStartRatio, context);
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
        if (style.Subdivisions < 0)
        {
            JsonData::Fail(context + ".subdivisions", "must not be negative.");
        }
        if (style.MaxPoints < 2)
        {
            JsonData::Fail(context + ".maxPoints", "must be at least 2.");
        }
    }
}

bool LucianSwordTrailLoader::Load(LucianSwordTrailStyleSet& outStyles, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kPath;
        const Json document = JsonData::LoadAsset(kPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "styles"}, true, context);
        LucianSwordTrailSettings defaults;
        const std::string defaultsContext = context + ".defaults";
        ReadStyle(JsonData::Object(document, "defaults", context), defaults, true, defaultsContext);
        Validate(defaults, defaultsContext);
        const Json& styles = JsonData::Object(document, "styles", context);
        const std::string stylesContext = context + ".styles";
        // 強度の名前は固定。未知の名前は打ち間違いとして拒否し、三つとも必須にする。
        JsonData::CheckKeys(styles, kStyleNames, true, stylesContext);
        LucianSwordTrailStyleSet result;
        for (std::size_t index = 0; index < LucianSwordTrailStyleSet::kStyleCount; ++index)
        {
            const std::string styleContext = stylesContext + "." + kStyleNames[index];
            const Json& value = JsonData::Object(styles, kStyleNames[index], stylesContext);
            LucianSwordTrailSettings style = defaults;
            ReadStyle(value, style, false, styleContext);
            Validate(style, styleContext);
            result.Styles[index] = std::move(style);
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
