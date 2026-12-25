#include "Object/Character/Lucian/Data/LucianRenderingSettingsLoader.h"

#include "File/JsonData.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

LucianRenderingSettings LucianRenderingSettingsLoader::Read(const nlohmann::json& document)
{
    using Json = nlohmann::json;
    const std::string context = std::string(RenderingSettingsLoader::kPath) + ".lucian";
    const Json& lucian = JsonData::Object(document, "lucian", RenderingSettingsLoader::kPath);
    JsonData::CheckKeys(lucian, {"faceSdfEnabled", "faceCastShadowEnabled", "faceShadowSampleOffset", "faceOutlineScale",
        "alphaDither"}, true, context);
    LucianRenderingSettings settings;
    JsonData::Read(lucian, "faceSdfEnabled", settings.IsFaceSDFEnabled, context);
    JsonData::Read(lucian, "faceCastShadowEnabled", settings.IsFaceCastShadowEnabled, context);
    JsonData::Read(lucian, "faceShadowSampleOffset", settings.FaceShadowSampleOffset, context);
    if (settings.FaceShadowSampleOffset < 0.0f || settings.FaceShadowSampleOffset > 10.0f)
    {
        JsonData::Fail(context + ".faceShadowSampleOffset", "must be 0 to 10.");
    }
    JsonData::Read(lucian, "faceOutlineScale", settings.FaceOutlineScale, context);
    if (settings.FaceOutlineScale < 0.0f || settings.FaceOutlineScale > 1.0f)
    {
        JsonData::Fail(context + ".faceOutlineScale", "must be 0 to 1.");
    }
    const std::string ditherContext = context + ".alphaDither";
    const Json& alphaDither = JsonData::Object(lucian, "alphaDither", context);
    JsonData::CheckKeys(alphaDither, {"nearFadeEnd", "nearFadeStart", "farFadeStart", "farFadeEnd",
        "ditherPatternSize"}, true, ditherContext);
    AlphaDitherParams& dither = settings.AlphaDither;
    JsonData::Read(alphaDither, "nearFadeEnd", dither.NearFadeEnd, ditherContext);
    JsonData::Read(alphaDither, "nearFadeStart", dither.NearFadeStart, ditherContext);
    JsonData::Read(alphaDither, "farFadeStart", dither.FarFadeStart, ditherContext);
    JsonData::Read(alphaDither, "farFadeEnd", dither.FarFadeEnd, ditherContext);
    JsonData::Read(alphaDither, "ditherPatternSize", dither.DitherPatternSize, ditherContext);
    if (!IsValidNearFade(dither.NearFadeEnd, dither.NearFadeStart))
    {
        JsonData::Fail(ditherContext, "near fade distances are invalid.");
    }
    if (!IsValidFarFade(dither.FarFadeStart, dither.FarFadeEnd))
    {
        JsonData::Fail(ditherContext, "far fade distances are invalid.");
    }
    if (dither.DitherPatternSize < 1.0f || dither.DitherPatternSize > 32.0f)
    {
        JsonData::Fail(ditherContext + ".ditherPatternSize", "must be 1 to 32.");
    }
    return settings;
}

bool LucianRenderingSettingsLoader::Load(LucianRenderingSettings& settings, std::string& message)
{
    LucianRenderingSettings loaded;
    if (!RenderingSettingsLoader::LoadSections([&loaded](const nlohmann::json& document) { loaded = Read(document); }, message))
    {
        return false;
    }
    settings = loaded;
    message = std::string("Loaded Lucian effects: ") + RenderingSettingsLoader::kPath;
    return true;
}

#if defined(_DEBUG)
void LucianRenderingSettingsLoader::Write(nlohmann::ordered_json& document, const LucianRenderingSettings& settings)
{
    nlohmann::ordered_json& lucian = document["lucian"];
    lucian["faceSdfEnabled"] = settings.IsFaceSDFEnabled;
    lucian["faceCastShadowEnabled"] = settings.IsFaceCastShadowEnabled;
    lucian["faceShadowSampleOffset"] = JsonData::Number(settings.FaceShadowSampleOffset);
    lucian["faceOutlineScale"] = JsonData::Number(settings.FaceOutlineScale);
    const AlphaDitherParams& dither = settings.AlphaDither;
    nlohmann::ordered_json& alphaDither = lucian["alphaDither"];
    alphaDither["nearFadeEnd"] = JsonData::Number(dither.NearFadeEnd);
    alphaDither["nearFadeStart"] = JsonData::Number(dither.NearFadeStart);
    alphaDither["farFadeStart"] = JsonData::Number(dither.FarFadeStart);
    alphaDither["farFadeEnd"] = JsonData::Number(dither.FarFadeEnd);
    alphaDither["ditherPatternSize"] = JsonData::Number(dither.DitherPatternSize);
}
#endif
