#include "RenderingSettings.h"

#include <filesystem>
#include <stdexcept>
#include <string>

#include "JsonData.h"
#include "JsonFile.h"
#include "LucianCharacter.h"
#include "Renderer.h"
#include "ResourceManager.h"
#include "ShadowMapPass.h"

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    void CheckDocument(const Json& document)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, RenderingSettings::kPath);
        JsonData::CheckKeys(document, {"formatVersion", "shadow", "defaultAlphaDither", "lucian"}, true,
            RenderingSettings::kPath);
    }

    ShadowSettings DecodeShadow(const Json& document)
    {
        const std::string context = std::string(RenderingSettings::kPath) + ".shadow";
        const Json& shadow = JsonData::Object(document, "shadow", RenderingSettings::kPath);
        JsonData::CheckKeys(shadow, {"enabled", "quality", "depthBias", "strength", "normalOffsetScale", "ndotlCutoff",
            "pcfRadius", "maxDistance", "firstSplitFraction", "secondSplitFraction", "cascadeBlendFraction",
            "casterMargin"}, true, context);
        ShadowSettings settings;
        int quality = 0;
        JsonData::Read(shadow, "quality", quality, context);
        if (quality < 0 || quality > 2) JsonData::Fail(context + ".quality", "must be 0, 1 or 2.");
        settings.Quality = static_cast<ShadowQuality>(quality);
        JsonData::Read(shadow, "pcfRadius", settings.PcfRadius, context);
        if (settings.PcfRadius < 0 || settings.PcfRadius > 3) JsonData::Fail(context + ".pcfRadius", "must be 0 to 3.");
        JsonData::Read(shadow, "enabled", settings.Enabled, context);
        JsonData::Read(shadow, "depthBias", settings.DepthBias, context);
        JsonData::Read(shadow, "strength", settings.Strength, context);
        JsonData::Read(shadow, "normalOffsetScale", settings.NormalOffsetScale, context);
        JsonData::Read(shadow, "ndotlCutoff", settings.ForcedShadowNdotLThreshold, context);
        JsonData::Read(shadow, "maxDistance", settings.MaxDistance, context);
        JsonData::Read(shadow, "firstSplitFraction", settings.FirstSplitFraction, context);
        JsonData::Read(shadow, "secondSplitFraction", settings.SecondSplitFraction, context);
        JsonData::Read(shadow, "cascadeBlendFraction", settings.CascadeBlendFraction, context);
        JsonData::Read(shadow, "casterMargin", settings.CasterMargin, context);
        if (settings != ShadowMapPass::SanitizeSettings(settings))
            JsonData::Fail(context, "contains values outside the allowed ranges.");
        return settings;
    }

    LucianRenderingSettings DecodeLucian(const Json& document)
    {
        const std::string context = std::string(RenderingSettings::kPath) + ".lucian";
        const Json& lucian = JsonData::Object(document, "lucian", RenderingSettings::kPath);
        JsonData::CheckKeys(lucian, {"faceSdfEnabled", "alphaDither"}, true, context);
        LucianRenderingSettings settings;
        JsonData::Read(lucian, "faceSdfEnabled", settings.FaceSDFEnabled, context);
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
        if (dither.NearFadeEnd > 100.0f || dither.NearFadeStart > 100.0f ||
            dither.FarFadeStart > 1000.0f || dither.FarFadeEnd > 1000.0f)
            JsonData::Fail(ditherContext, "fade distances are out of range.");
        if (dither.DitherPatternSize < 1.0f || dither.DitherPatternSize > 32.0f)
            JsonData::Fail(ditherContext + ".ditherPatternSize", "must be 1 to 32.");
        if (dither.NearFadeEnd < 0.0f || dither.NearFadeStart < dither.NearFadeEnd ||
            dither.FarFadeStart < 0.0f || dither.FarFadeEnd < dither.FarFadeStart)
            JsonData::Fail(ditherContext, "fade distances are invalid.");
        return settings;
    }

    // Lucian 以外のモデルは近距離フェードだけを使う。
    AlphaDitherParams DecodeDefaultAlphaDither(const Json& document)
    {
        const std::string context = std::string(RenderingSettings::kPath) + ".defaultAlphaDither";
        const Json& dither = JsonData::Object(document, "defaultAlphaDither", RenderingSettings::kPath);
        JsonData::CheckKeys(dither, {"nearFadeEnd", "nearFadeStart", "ditherPatternSize"}, true, context);
        AlphaDitherParams params;
        JsonData::Read(dither, "nearFadeEnd", params.NearFadeEnd, context);
        JsonData::Read(dither, "nearFadeStart", params.NearFadeStart, context);
        JsonData::Read(dither, "ditherPatternSize", params.DitherPatternSize, context);
        if (params.NearFadeEnd < 0.0f || params.NearFadeStart < params.NearFadeEnd || params.NearFadeStart > 100.0f)
            JsonData::Fail(context, "near fade distances are invalid.");
        if (params.DitherPatternSize < 1.0f || params.DitherPatternSize > 32.0f)
            JsonData::Fail(context + ".ditherPatternSize", "must be 1 to 32.");
        return params;
    }

    // 読み取れる文書だけを返す。壊れた元ファイルは上書きしない。
    Json LoadDocument()
    {
        Json document = JsonData::LoadAsset(RenderingSettings::kPath);
        CheckDocument(document);
        DecodeShadow(document);
        DecodeDefaultAlphaDither(document);
        DecodeLucian(document);
        return document;
    }

#if defined(_DEBUG)
    void SaveDocument(const Json& document)
    {
        std::string resolved, error;
        if (!ResourceManager::ResolvePath(RenderingSettings::kPath, resolved, error)) throw std::runtime_error(error);
        JsonFile::Save(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), document);
    }
#endif
}

bool RenderingSettings::Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
{
    try
    {
        const Json document = LoadDocument();
        const ShadowSettings settings = DecodeShadow(document);
        if (!shadowPass.SetSettings(renderer, settings))
            throw std::runtime_error("Cannot apply shadow quality; previous resources preserved.");
        renderer.SetDefaultAlphaDither(DecodeDefaultAlphaDither(document));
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
bool RenderingSettings::Save(const ShadowMapPass& shadowPass, std::string& message)
{
    try
    {
        Json document = LoadDocument();
        Json& shadow = document["shadow"];
        const ShadowSettings& settings = shadowPass.GetSettings();
        shadow["enabled"] = settings.Enabled;
        shadow["quality"] = static_cast<int>(settings.Quality);
        shadow["depthBias"] = JsonData::Number(settings.DepthBias);
        shadow["strength"] = JsonData::Number(settings.Strength);
        shadow["normalOffsetScale"] = JsonData::Number(settings.NormalOffsetScale);
        shadow["ndotlCutoff"] = JsonData::Number(settings.ForcedShadowNdotLThreshold);
        shadow["pcfRadius"] = settings.PcfRadius;
        shadow["maxDistance"] = JsonData::Number(settings.MaxDistance);
        shadow["firstSplitFraction"] = JsonData::Number(settings.FirstSplitFraction);
        shadow["secondSplitFraction"] = JsonData::Number(settings.SecondSplitFraction);
        shadow["cascadeBlendFraction"] = JsonData::Number(settings.CascadeBlendFraction);
        shadow["casterMargin"] = JsonData::Number(settings.CasterMargin);
        DecodeShadow(document);
        SaveDocument(document);
        message = std::string("Saved ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettings::SaveLucianSettings(const LucianRenderingSettings& settings, std::string& message)
{
    try
    {
        Json document = LoadDocument();
        Json& lucian = document["lucian"];
        lucian["faceSdfEnabled"] = settings.FaceSDFEnabled;
        const AlphaDitherParams& dither = settings.AlphaDither;
        Json& alphaDither = lucian["alphaDither"];
        alphaDither["nearFadeEnd"] = JsonData::Number(dither.NearFadeEnd);
        alphaDither["nearFadeStart"] = JsonData::Number(dither.NearFadeStart);
        alphaDither["farFadeStart"] = JsonData::Number(dither.FarFadeStart);
        alphaDither["farFadeEnd"] = JsonData::Number(dither.FarFadeEnd);
        alphaDither["ditherPatternSize"] = JsonData::Number(dither.DitherPatternSize);
        DecodeLucian(document);
        SaveDocument(document);
        message = std::string("Saved Lucian effects: ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
#endif

bool RenderingSettings::LoadLucianSettings(LucianRenderingSettings& settings, std::string& message)
{
    try
    {
        settings = DecodeLucian(LoadDocument());
        message = std::string("Loaded Lucian effects: ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

void RenderingSettings::ApplyLucianSettings(const LucianRenderingSettings& settings, LucianCharacter& lucian)
{
    lucian.SetFaceSDFEnabled(settings.FaceSDFEnabled);
    lucian.GetAlphaDitherParams() = settings.AlphaDither;
}

bool RenderingSettings::LoadLucianSettings(LucianCharacter& lucian, std::string& message)
{
    LucianRenderingSettings settings;
    if (!LoadLucianSettings(settings, message)) return false;
    ApplyLucianSettings(settings, lucian);
    return true;
}
