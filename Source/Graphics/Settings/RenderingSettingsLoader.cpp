#include "Graphics/Settings/RenderingSettingsLoader.h"

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

#include "Camera/CameraInteractionSettingsLoader.h"

#include "File/JsonData.h"
#include "File/JsonFile.h"

#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"

#include "File/AssetPath.h"

namespace
{
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;
    constexpr int kFormatVersion = 2;

    void CheckDocument(const Json& document)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(document, {"formatVersion", "shadow", "toneMapping", "bloom", "colorGrading", "fxaa", "outline", "defaultAlphaDither", "cameraOcclusion", "cameraShake", "lucian"}, true,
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

    // rendering.json の outline 内の鍵名。OutlineEntries と同じ順。
    constexpr std::array<const char*, kSceneObjectTypeCount + 2> kOutlineTypeKeys{
        "stageGround", "stagePlatform", "stageRamp", "stageCylinder", "lucian", "enemyRobot", "enemyRobotRanged", "goal",
        "lucianSword", "lucianDrone"};

    std::array<OutlineSettings*, kOutlineTypeKeys.size()> OutlineEntries(ObjectOutlineSettings& settings)
    {
        return {&settings.Get(SceneObjectType::StageGround), &settings.Get(SceneObjectType::StagePlatform),
            &settings.Get(SceneObjectType::StageRamp), &settings.Get(SceneObjectType::StageCylinder),
            &settings.Get(SceneObjectType::Lucian), &settings.Get(SceneObjectType::EnemyRobot),
            &settings.Get(SceneObjectType::EnemyRobotRanged), &settings.Get(SceneObjectType::Goal), &settings.LucianSword, &settings.LucianDrone};
    }
    constexpr std::array<const char*, 6> kOutlineValueKeys{
        "enabled", "color", "nearDistance", "farDistance", "nearExpansion", "farExpansion"};

    OutlineSettings DecodeOutlineValues(const Json& value, OutlineSettings settings, bool isAllRequired,
        const std::string& context)
    {
        JsonData::RequireObject(value, context);
        JsonData::CheckKeys(value, kOutlineValueKeys, isAllRequired, context);
        JsonData::Read(value, "enabled", settings.IsEnabled, context);
        JsonData::Read(value, "color", settings.Color, context);
        JsonData::Read(value, "nearDistance", settings.NearDistance, context);
        JsonData::Read(value, "farDistance", settings.FarDistance, context);
        JsonData::Read(value, "nearExpansion", settings.NearExpansion, context);
        JsonData::Read(value, "farExpansion", settings.FarExpansion, context);
        const DirectX::SimpleMath::Color& color = settings.Color;
        if (color.x < 0.0f || color.y < 0.0f || color.z < 0.0f || color.w < 0.0f || color.w > 1.0f)
        {
            JsonData::Fail(context + ".color", "must be a linear color with alpha 0 to 1.");
        }
        if (settings.NearDistance < 0.0f || settings.FarDistance < settings.NearDistance || settings.FarDistance > 10000.0f)
        {
            JsonData::Fail(context, "distances must satisfy 0 <= nearDistance <= farDistance <= 10000.");
        }
        if (settings.NearExpansion < 0.0f || settings.NearExpansion > 1.0f ||
            settings.FarExpansion < 0.0f || settings.FarExpansion > 1.0f)
        {
            JsonData::Fail(context, "expansions must be 0 to 1.");
        }
        return settings;
    }

    // defaults は全鍵必須。各種類は差分だけを書き、書かない種類は defaults を使う。
    ObjectOutlineSettings DecodeOutline(const Json& document, OutlineSettings& outDefaults)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".outline";
        const Json& outline = JsonData::Object(document, "outline", RenderingSettingsLoader::kPath);
        std::array<const char*, kOutlineTypeKeys.size() + 1> keys{};
        keys[0] = "defaults";
        for (std::size_t i = 0; i < kOutlineTypeKeys.size(); ++i) keys[i + 1] = kOutlineTypeKeys[i];
        JsonData::CheckKeys(outline, keys, false, context);
        outDefaults = DecodeOutlineValues(JsonData::Object(outline, "defaults", context), OutlineSettings{}, true,
            context + ".defaults");
        ObjectOutlineSettings settings;
        const std::array<OutlineSettings*, kOutlineTypeKeys.size()> entries = OutlineEntries(settings);
        for (std::size_t i = 0; i < kOutlineTypeKeys.size(); ++i)
        {
            const char* key = kOutlineTypeKeys[i];
            *entries[i] = (outline.contains(key))
                ? DecodeOutlineValues(outline.at(key), outDefaults, false, context + "." + key) : outDefaults;
        }
        return settings;
    }

    ObjectOutlineSettings DecodeOutline(const Json& document)
    {
        OutlineSettings defaults;
        return DecodeOutline(document, defaults);
    }

    LucianRenderingSettings DecodeLucian(const Json& document)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".lucian";
        const Json& lucian = JsonData::Object(document, "lucian", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(lucian, {"faceSdfEnabled", "faceCastShadowEnabled", "faceShadowSampleOffset", "alphaDither", "droneProjectileCamera"},
            true, context);
        LucianRenderingSettings settings;
        JsonData::Read(lucian, "faceSdfEnabled", settings.IsFaceSDFEnabled, context);
        JsonData::Read(lucian, "faceCastShadowEnabled", settings.IsFaceCastShadowEnabled, context);
        JsonData::Read(lucian, "faceShadowSampleOffset", settings.FaceShadowSampleOffset, context);
        if (settings.FaceShadowSampleOffset < 0.0f || settings.FaceShadowSampleOffset > 10.0f)
        {
            JsonData::Fail(context + ".faceShadowSampleOffset", "must be 0 to 10.");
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
        CameraInteractionSettingsLoader::Read(JsonData::Object(lucian, "droneProjectileCamera", context),
            settings.DroneProjectileCameraInteraction, context + ".droneProjectileCamera");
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

    void DecodeCameraOcclusion(const Json& document, RenderingSettingsData& data)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".cameraOcclusion";
        const Json& value = JsonData::Object(document, "cameraOcclusion", RenderingSettingsLoader::kPath);
        JsonData::CheckKeys(value, {"opacity", "fadeRatePerSecond", "restoreRatePerSecond"}, true, context);
        JsonData::Read(value, "opacity", data.CameraOcclusionOpacity, context);
        JsonData::Read(value, "fadeRatePerSecond", data.CameraOcclusionFadeRatePerSecond, context);
        JsonData::Read(value, "restoreRatePerSecond", data.CameraOcclusionRestoreRatePerSecond, context);
        if (data.CameraOcclusionOpacity < 0.0f || data.CameraOcclusionOpacity > 1.0f)
        {
            JsonData::Fail(context + ".opacity", "must be between 0 and 1.");
        }
        if (data.CameraOcclusionFadeRatePerSecond <= 0.0f || data.CameraOcclusionRestoreRatePerSecond <= 0.0f)
        {
            JsonData::Fail(context, "fade rates must be positive.");
        }
    }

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

    CameraShakeSettings DecodeCameraShake(const Json& document)
    {
        const Json& shake = JsonData::Object(document, "cameraShake", RenderingSettingsLoader::kPath);
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".cameraShake";
        JsonData::CheckKeys(shake, {"medium", "heavy"}, true, context);
        return {DecodeCameraShakeProfile(shake, "medium", context), DecodeCameraShakeProfile(shake, "heavy", context)};
    }

    // 文書全体を検証する。一部だけを書き換えた保存前にも同じ検証を通す。
    void ValidateDocument(const Json& document)
    {
        CheckDocument(document);
        DecodeShadow(document);
        DecodeToneMapping(document);
        DecodeBloom(document);
        DecodeColorGrading(document);
        DecodeFxaa(document);
        DecodeOutline(document);
        DecodeDefaultAlphaDither(document);
        RenderingSettingsData cameraData;
        DecodeCameraOcclusion(document, cameraData);
        DecodeCameraShake(document);
        DecodeLucian(document);
    }

    // 読み取れる文書だけを返す。壊れた元ファイルは上書きしない。
    Json LoadDocument()
    {
        Json document = JsonData::LoadAsset(RenderingSettingsLoader::kPath);
        ValidateDocument(document);
        return document;
    }

#if defined(_DEBUG)
    std::filesystem::path ResolveDocumentPath()
    {
        std::string resolved, error;
        if (!AssetPath::Resolve(RenderingSettingsLoader::kPath, resolved, error))
        {
            throw std::runtime_error(error);
        }
        return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    }

    // 一部の区画だけを書き換える保存用。手書きの項目順を保って読み込む。
    OrderedJson LoadEditableDocument()
    {
        OrderedJson document = JsonFile::LoadOrdered(ResolveDocumentPath());
        ValidateDocument(Json(document));
        return document;
    }

    // 書き換えた文書全体を検証してから保存する。
    void SaveDocument(const OrderedJson& document)
    {
        ValidateDocument(Json(document));
        JsonFile::Save(ResolveDocumentPath(), document);
    }
#endif
}

bool RenderingSettingsLoader::Load(RenderingSettingsData& outData, std::string& message)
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
        DecodeCameraOcclusion(document, data);
        data.CameraShake = DecodeCameraShake(document);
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

#if defined(_DEBUG)
bool RenderingSettingsLoader::Save(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess,
    std::string& message)
{
    try
    {
        OrderedJson document = LoadEditableDocument();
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

bool RenderingSettingsLoader::SaveLucianSettings(const LucianRenderingSettings& settings, std::string& message)
{
    try
    {
        OrderedJson document = LoadEditableDocument();
        OrderedJson& lucian = document["lucian"];
        lucian["faceSdfEnabled"] = settings.IsFaceSDFEnabled;
        lucian["faceCastShadowEnabled"] = settings.IsFaceCastShadowEnabled;
        lucian["faceShadowSampleOffset"] = JsonData::Number(settings.FaceShadowSampleOffset);
        const AlphaDitherParams& dither = settings.AlphaDither;
        OrderedJson& alphaDither = lucian["alphaDither"];
        alphaDither["nearFadeEnd"] = JsonData::Number(dither.NearFadeEnd);
        alphaDither["nearFadeStart"] = JsonData::Number(dither.NearFadeStart);
        alphaDither["farFadeStart"] = JsonData::Number(dither.FarFadeStart);
        alphaDither["farFadeEnd"] = JsonData::Number(dither.FarFadeEnd);
        alphaDither["ditherPatternSize"] = JsonData::Number(dither.DitherPatternSize);
        OrderedJson projectile = OrderedJson::object();
        CameraInteractionSettingsLoader::Write(projectile, settings.DroneProjectileCameraInteraction);
        lucian["droneProjectileCamera"] = std::move(projectile);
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

bool RenderingSettingsLoader::LoadOutlineSettings(ObjectOutlineSettings& settings, std::string& message)
{
    try
    {
        settings = DecodeOutline(LoadDocument());
        message = std::string("Loaded outlines: ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

#if defined(_DEBUG)
bool RenderingSettingsLoader::SaveOutlineSettings(const ObjectOutlineSettings& settings, std::string& message)
{
    try
    {
        OrderedJson document = LoadEditableDocument();
        OutlineSettings defaults;
        DecodeOutline(Json(document), defaults);
        OrderedJson& outline = document["outline"];
        ObjectOutlineSettings values = settings;
        const std::array<OutlineSettings*, kOutlineTypeKeys.size()> entries = OutlineEntries(values);
        for (std::size_t i = 0; i < kOutlineTypeKeys.size(); ++i)
        {
            const OutlineSettings& value = *entries[i];
            OrderedJson difference = OrderedJson::object();
            if (value.IsEnabled != defaults.IsEnabled)
            {
                difference["enabled"] = value.IsEnabled;
            }
            if (value.Color != defaults.Color)
            {
                difference["color"] = OrderedJson::array({JsonData::Number(value.Color.x), JsonData::Number(value.Color.y),
                    JsonData::Number(value.Color.z), JsonData::Number(value.Color.w)});
            }
            if (value.NearDistance != defaults.NearDistance)
            {
                difference["nearDistance"] = JsonData::Number(value.NearDistance);
            }
            if (value.FarDistance != defaults.FarDistance)
            {
                difference["farDistance"] = JsonData::Number(value.FarDistance);
            }
            if (value.NearExpansion != defaults.NearExpansion)
            {
                difference["nearExpansion"] = JsonData::Number(value.NearExpansion);
            }
            if (value.FarExpansion != defaults.FarExpansion)
            {
                difference["farExpansion"] = JsonData::Number(value.FarExpansion);
            }
            if (difference.empty())
            {
                outline.erase(kOutlineTypeKeys[i]);
            }
            else
            {
                outline[kOutlineTypeKeys[i]] = std::move(difference);
            }
        }
        SaveDocument(document);
        message = std::string("Saved outlines: ") + kPath;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
#endif

bool RenderingSettingsLoader::LoadLucianSettings(LucianRenderingSettings& settings, std::string& message)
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
