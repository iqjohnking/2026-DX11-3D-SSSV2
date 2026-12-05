#include "Graphics/Settings/RenderingSettingsLoader.h"

#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

#include "File/JsonData.h"
#include "File/JsonFile.h"

#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"

#include "File/AssetPath.h"

namespace
{
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;
    constexpr int kFormatVersion = 3;

    void CheckDocument(const Json& document)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(document, {"formatVersion", "shadow", "toneMapping", "bloom", "colorGrading", "fxaa", "outline", "defaultAlphaDither", "lucian"}, false,
            RenderingSettingsLoader::kPath);
    }

    ShadowSettings DecodeShadow(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".shadow";
        const Json& shadow = JsonData::Object(document, "shadow", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(shadow, {"enabled", "quality", "depthBias", "strength", "normalOffsetScale", "ndotlCutoff",
            "pcfRadius", "maxDistance", "firstSplitFraction", "secondSplitFraction", "cascadeBlendFraction",
            "casterMargin"}, true, context);
        ShadowSettings settings;
        int quality = 0;
        JsonData::Read(shadow, "quality", quality, context);
        if (quality < 0 || quality > 2)
        {
            JsonData::Fail(context + ".quality", "must be 0, 1 or 2.");
        }
        settings.Quality = static_cast<ShadowQuality>(quality);
        JsonData::Read(shadow, "pcfRadius", settings.PcfRadius, context);
        if (settings.PcfRadius < 0 || settings.PcfRadius > 3)
        {
            JsonData::Fail(context + ".pcfRadius", "must be 0 to 3.");
        }
        JsonData::Read(shadow, "enabled", settings.IsEnabled, context);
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
        {
            JsonData::Fail(context, "contains values outside the allowed ranges.");
        }
        return settings;
    }

    ToneMappingSettings DecodeToneMapping(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".toneMapping";
        const Json& toneMapping = JsonData::Object(document, "toneMapping", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(toneMapping, {"enabled", "exposure"}, true, context);
        ToneMappingSettings settings;
        JsonData::Read(toneMapping, "enabled", settings.IsEnabled, context);
        JsonData::Read(toneMapping, "exposure", settings.Exposure, context);
        if (settings != ToneMappingPass::SanitizeSettings(settings))
        {
            JsonData::Fail(context + ".exposure", "must be 0.01 to 16.");
        }
        return settings;
    }

    BloomSettings DecodeBloom(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".bloom";
        const Json& bloom = JsonData::Object(document, "bloom", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(bloom, {"enabled", "threshold", "intensity", "blurIterations", "extractMaxChannel"}, true,
            context);
        BloomSettings settings;
        JsonData::Read(bloom, "enabled", settings.IsEnabled, context);
        JsonData::Read(bloom, "threshold", settings.Threshold, context);
        JsonData::Read(bloom, "intensity", settings.Intensity, context);
        JsonData::Read(bloom, "blurIterations", settings.BlurIterations, context);
        JsonData::Read(bloom, "extractMaxChannel", settings.IsMaxChannelExtractionEnabled, context);
        const BloomSettings valid = BloomPass::SanitizeSettings(settings);
        if (settings.Threshold != valid.Threshold)
        {
            JsonData::Fail(context + ".threshold", "must be 0 to 16.");
        }
        if (settings.Intensity != valid.Intensity)
        {
            JsonData::Fail(context + ".intensity", "must be 0 to 8.");
        }
        if (settings.BlurIterations != valid.BlurIterations)
        {
            JsonData::Fail(context + ".blurIterations", "must be 1 to 16.");
        }
        return settings;
    }

    ColorGradingSettings DecodeColorGrading(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".colorGrading";
        const Json& grading = JsonData::Object(document, "colorGrading", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(grading, {"enabled", "contrast", "saturation", "temperature"}, true, context);
        ColorGradingSettings settings;
        JsonData::Read(grading, "enabled", settings.IsEnabled, context);
        JsonData::Read(grading, "contrast", settings.Contrast, context);
        JsonData::Read(grading, "saturation", settings.Saturation, context);
        JsonData::Read(grading, "temperature", settings.Temperature, context);
        const ColorGradingSettings valid = ColorGradingPass::SanitizeSettings(settings);
        if (settings.Contrast != valid.Contrast)
        {
            JsonData::Fail(context + ".contrast", "must be 0 to 2.");
        }
        if (settings.Saturation != valid.Saturation)
        {
            JsonData::Fail(context + ".saturation", "must be 0 to 2.");
        }
        if (settings.Temperature != valid.Temperature)
        {
            JsonData::Fail(context + ".temperature", "must be -1 to 1.");
        }
        return settings;
    }

    FxaaSettings DecodeFxaa(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".fxaa";
        const Json& fxaa = JsonData::Object(document, "fxaa", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(fxaa, {"enabled"}, true, context);
        FxaaSettings settings;
        JsonData::Read(fxaa, "enabled", settings.IsEnabled, context);
        return settings;
    }

    // 個別の距離設定がない物体に共通値を使う。
    AlphaDitherParams DecodeDefaultAlphaDither(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".defaultAlphaDither";
        const Json& dither = JsonData::Object(document, "defaultAlphaDither", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(dither, {"nearFadeEnd", "nearFadeStart", "farFadeStart", "farFadeEnd", "ditherPatternSize"}, true, context);
        AlphaDitherParams params;
        JsonData::Read(dither, "nearFadeEnd", params.NearFadeEnd, context);
        JsonData::Read(dither, "nearFadeStart", params.NearFadeStart, context);
        JsonData::Read(dither, "farFadeStart", params.FarFadeStart, context);
        JsonData::Read(dither, "farFadeEnd", params.FarFadeEnd, context);
        if (!IsValidFarFade(params.FarFadeStart, params.FarFadeEnd))
        {
            JsonData::Fail(context, "far fade distances are invalid.");
        }
        JsonData::Read(dither, "ditherPatternSize", params.DitherPatternSize, context);
        if (!IsValidNearFade(params.NearFadeEnd, params.NearFadeStart))
        {
            JsonData::Fail(context, "near fade distances are invalid.");
        }
        if (params.DitherPatternSize < 1.0f || params.DitherPatternSize > 32.0f)
        {
            JsonData::Fail(context + ".ditherPatternSize", "must be 1 to 32.");
        }
        return params;
    }

    // 実行時に必要な区画だけを読めるよう、ここでは文書の共通部分だけを確認する。
    Json LoadDocument()
    {
        Json document = JsonData::LoadAsset(RenderingSettingsLoader::kPath);
        CheckDocument(document);
        return document;
    }

#if defined(_DEBUG)
    // 一部だけを書き換える場合も、保存前後で全区画を確認する。
    void ValidateDocument(const Json& document, const RenderingSettingsLoader::SectionReader& validateOtherSections)
    {
        CheckDocument(document);
        DecodeShadow(document);
        DecodeToneMapping(document);
        DecodeBloom(document);
        DecodeColorGrading(document);
        DecodeFxaa(document);
        DecodeDefaultAlphaDither(document);
        if (validateOtherSections)
        {
            validateOtherSections(document);
        }
    }

    // 一部の区画だけを書き換える保存用。手書きの項目順を保って読み込む。
    OrderedJson LoadEditableDocument(const RenderingSettingsLoader::SectionReader& validateOtherSections)
    {
        OrderedJson document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(RenderingSettingsLoader::kPath));
        ValidateDocument(Json(document), validateOtherSections);
        return document;
    }

    // 書き換えた文書全体を検証してから保存する。
    void SaveDocument(const OrderedJson& document, const RenderingSettingsLoader::SectionReader& validateOtherSections)
    {
        ValidateDocument(Json(document), validateOtherSections);
        JsonFile::Save(AssetPath::ResolveFilePath(RenderingSettingsLoader::kPath), document);
    }
#endif
}

// ===== 読み込み =====

bool RenderingSettingsLoader::Load(RenderingSettingsData& outData, std::string& message, const SectionReader& readOtherSections)
{
    try
    {
        const Json document = LoadDocument();
        RenderingSettingsData data;
        data.Shadow = DecodeShadow(document);
        data.ToneMapping = DecodeToneMapping(document);
        data.Bloom = DecodeBloom(document);
        data.ColorGrading = DecodeColorGrading(document);
        data.Fxaa = DecodeFxaa(document);
        data.DefaultAlphaDither = DecodeDefaultAlphaDither(document);
        if (readOtherSections)
        {
            readOtherSections(document);
        }
        outData = std::move(data);
        message = std::string("Loaded ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettingsLoader::LoadSections(const SectionReader& read, std::string& message)
{
    try
    {
        read(LoadDocument());
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

// ===== 書き込み（Debug のみ） =====

#if defined(_DEBUG)
bool RenderingSettingsLoader::Save(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess,
    const SectionReader& validateOtherSections, const SectionWriter& writeOtherSections, std::string& message)
{
    try
    {
        OrderedJson document = LoadEditableDocument(validateOtherSections);
        OrderedJson& shadow = document["shadow"];
        const ShadowSettings& settings = shadowPass.GetSettings();
        shadow["enabled"] = settings.IsEnabled;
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
        OrderedJson& toneMapping = document["toneMapping"];
        const ToneMappingSettings& toneMappingSettings = postProcess.GetToneMappingPass().GetSettings();
        toneMapping["enabled"] = toneMappingSettings.IsEnabled;
        toneMapping["exposure"] = JsonData::Number(toneMappingSettings.Exposure);
        const BloomSettings& bloom = postProcess.GetBloomPass().GetSettings();
        document["bloom"] = {{"enabled", bloom.IsEnabled}, {"threshold", JsonData::Number(bloom.Threshold)},
            {"intensity", JsonData::Number(bloom.Intensity)}, {"blurIterations", bloom.BlurIterations},
            {"extractMaxChannel", bloom.IsMaxChannelExtractionEnabled}};
        const ColorGradingSettings& grading = postProcess.GetColorGradingPass().GetSettings();
        document["colorGrading"] = {{"enabled", grading.IsEnabled}, {"contrast", JsonData::Number(grading.Contrast)},
            {"saturation", JsonData::Number(grading.Saturation)}, {"temperature", JsonData::Number(grading.Temperature)}};
        document["fxaa"] = {{"enabled", postProcess.GetFxaaPass().GetSettings().IsEnabled}};
        if (writeOtherSections)
        {
            writeOtherSections(document);
        }
        SaveDocument(document, validateOtherSections);
        message = std::string("Saved ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettingsLoader::SaveSections(const SectionReader& validateOtherSections, const SectionWriter& write, std::string& message)
{
    try
    {
        OrderedJson document = LoadEditableDocument(validateOtherSections);
        write(document);
        SaveDocument(document, validateOtherSections);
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
