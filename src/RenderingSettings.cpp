#include "RenderingSettings.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "JsonFile.h"
#include "LucianCharacter.h"
#include "ResourceManager.h"
#include "SceneBase.h"
#include "ShadowMapPass.h"

namespace
{
    using Json = nlohmann::json;

    struct SceneSettingsData
    {
        DirectionalLightSettings Lighting{};
        ToonSettings Toon{};
        bool FaceSDFEnabled = LucianCharacter::kDefaultFaceSDFEnabled;
        AlphaDitherParams AlphaDither = LucianCharacter::GetDefaultAlphaDitherParams();
        bool HasLucianSettings = false;
    };

    std::filesystem::path SettingsPath()
    {
        std::string path, error;
        if (!ResourceManager::ResolvePath("config/rendering.json", path, error))
            throw std::runtime_error(error);
        return std::filesystem::path(std::u8string(path.begin(), path.end()));
    }

    ShadowSettings Decode(const nlohmann::json& document)
    {
        if (!document.is_object()) throw std::runtime_error("Rendering settings must be an object.");
        ShadowSettings settings;
        if (!document.contains("shadow")) return settings;
        const nlohmann::json& shadow = document.at("shadow");
        if (!shadow.is_object()) throw std::runtime_error("Shadow settings must be an object.");
        for (const char* key : {"quality", "pcfRadius"})
        {
            if (!shadow.contains(key)) continue;
            const nlohmann::json& value = shadow.at(key);
            const double maximum = (std::string(key) == "quality") ? 2.0 : 3.0;
            if (!value.is_number_integer() || value.get<double>() < 0.0 || value.get<double>() > maximum)
                throw std::runtime_error("Shadow quality and PCF radius must be valid integers.");
        }
        settings.Enabled = shadow.value("enabled", settings.Enabled);
        settings.Quality = static_cast<ShadowQuality>(shadow.value("quality", static_cast<int>(settings.Quality)));
        settings.DepthBias = shadow.value("depthBias", settings.DepthBias);
        settings.Strength = shadow.value("strength", settings.Strength);
        settings.NormalOffsetScale = shadow.value("normalOffsetScale", settings.NormalOffsetScale);
        settings.ForcedShadowNdotLThreshold = shadow.value("ndotlCutoff", settings.ForcedShadowNdotLThreshold);
        settings.PcfRadius = shadow.value("pcfRadius", settings.PcfRadius);
        settings.MaxDistance = shadow.value("maxDistance", settings.MaxDistance);
        settings.FirstSplitFraction = shadow.value("firstSplitFraction", settings.FirstSplitFraction);
        settings.SecondSplitFraction = shadow.value("secondSplitFraction", settings.SecondSplitFraction);
        settings.CascadeBlendFraction = shadow.value("cascadeBlendFraction", settings.CascadeBlendFraction);
        settings.CasterMargin = shadow.value("casterMargin", settings.CasterMargin);
        if (settings != ShadowMapPass::SanitizeSettings(settings))
            throw std::runtime_error("Shadow settings contain invalid values; original file preserved.");
        return settings;
    }

    float ReadFloat(const Json& object, const char* key, float defaultValue)
    {
        if (!object.contains(key))
            return defaultValue;
        const nlohmann::json& value = object.at(key);
        if (!value.is_number())
            throw std::runtime_error(std::string("Expected a number for ") + key + ".");
        const double number = value.get<double>();
        const auto result = static_cast<float>(number);
        if (!std::isfinite(number) || !std::isfinite(result))
            throw std::runtime_error(std::string("Expected a finite number for ") + key + ".");
        return result;
    }

    float ReadRange(const Json& object, const char* key, float defaultValue, float minimum, float maximum)
    {
        const float value = ReadFloat(object, key, defaultValue);
        if (value < minimum || value > maximum)
            throw std::runtime_error(std::string("Value out of range for ") + key + ".");
        return value;
    }

    bool ReadBool(const Json& object, const char* key, bool defaultValue)
    {
        if (!object.contains(key))
            return defaultValue;
        const nlohmann::json& value = object.at(key);
        if (!value.is_boolean())
            throw std::runtime_error(std::string("Expected a boolean for ") + key + ".");
        return value.get<bool>();
    }

    DirectX::SimpleMath::Color ReadColor(
        const Json& object,
        const char* key,
        const DirectX::SimpleMath::Color& defaultValue)
    {
        if (!object.contains(key))
            return defaultValue;
        const nlohmann::json& value = object.at(key);
        if (!value.is_array() || value.size() != 4)
            throw std::runtime_error(std::string("Expected four color values for ") + key + ".");
        float components[4]{};
        for (std::size_t index = 0; index < 4; ++index)
        {
            if (!value[index].is_number())
                throw std::runtime_error(std::string("Expected numeric color values for ") + key + ".");
            const double component = value[index].get<double>();
            const auto converted = static_cast<float>(component);
            if (!std::isfinite(component) || !std::isfinite(converted))
                throw std::runtime_error(std::string("Expected finite color values for ") + key + ".");
            components[index] = converted;
        }
        return {components[0], components[1], components[2], components[3]};
    }

    DirectX::SimpleMath::Vector4 ReadDirection(
        const Json& object,
        const DirectX::SimpleMath::Vector4& defaultValue)
    {
        if (!object.contains("direction"))
            return defaultValue;
        const nlohmann::json& value = object.at("direction");
        if (!value.is_array() || value.size() != 3)
            throw std::runtime_error("Expected three direction values.");
        double components[3]{};
        for (std::size_t index = 0; index < 3; ++index)
        {
            if (!value[index].is_number())
                throw std::runtime_error("Expected numeric direction values.");
            components[index] = value[index].get<double>();
            if (!std::isfinite(components[index]))
                throw std::runtime_error("Expected finite direction values.");
        }
        const double length = std::hypot(components[0], components[1], components[2]);
        if (length <= 1.0e-6)
            throw std::runtime_error("Light direction must not be zero.");
        return {
            static_cast<float>(components[0] / length),
            static_cast<float>(components[1] / length),
            static_cast<float>(components[2] / length),
            0.0f};
    }

    ToonAreaSettings DecodeToonArea(
        const Json& toon,
        const char* key,
        ToonAreaSettings settings,
        float maxSmoothness)
    {
        if (!toon.contains(key))
        {
            settings.ShadowSmoothness = std::min(settings.ShadowSmoothness, maxSmoothness);
            return settings;
        }
        const nlohmann::json& area = toon.at(key);
        if (!area.is_object())
            throw std::runtime_error(std::string("Toon settings must be an object: ") + key + ".");
        settings.ShadowColor = ReadColor(area, "shadowColor", settings.ShadowColor);
        settings.ShadowThreshold = ReadRange(area, "shadowThreshold", settings.ShadowThreshold, 0.0f, 1.0f);
        settings.ShadowSmoothness = std::min(
            ReadRange(area, "shadowSmoothness", settings.ShadowSmoothness, 0.0f, 0.5f),
            maxSmoothness);
        settings.MinLight = ReadRange(area, "minLight", settings.MinLight, 0.0f, 1.0f);
        return settings;
    }

    SceneSettingsData DecodeSceneSettings(const Json& document, SceneName sceneName, SceneSettingsData settings = {})
    {
        if (!document.is_object())
            throw std::runtime_error("Rendering settings must be an object.");
        if (!document.contains("scenes"))
            return settings;
        const nlohmann::json& scenes = document.at("scenes");
        if (!scenes.is_object())
            throw std::runtime_error("Scene rendering settings must be an object.");
        const char* name = GetSceneNameText(sceneName);
        if (!scenes.contains(name))
            return settings;
        const nlohmann::json& scene = scenes.at(name);
        if (!scene.is_object())
            throw std::runtime_error(std::string("Scene settings must be an object: ") + name + ".");

        if (scene.contains("lighting"))
        {
            const nlohmann::json& lighting = scene.at("lighting");
            if (!lighting.is_object())
                throw std::runtime_error("Scene lighting settings must be an object.");
            settings.Lighting.Ambient = ReadColor(lighting, "ambient", settings.Lighting.Ambient);
            settings.Lighting.Diffuse = ReadColor(lighting, "diffuse", settings.Lighting.Diffuse);
            settings.Lighting.Direction = ReadDirection(lighting, settings.Lighting.Direction);
        }

        if (scene.contains("toon"))
        {
            const nlohmann::json& toon = scene.at("toon");
            if (!toon.is_object())
                throw std::runtime_error("Scene Toon settings must be an object.");
            settings.Toon.BodyToon = DecodeToonArea(toon, "body", settings.Toon.BodyToon, 0.5f);
            settings.Toon.FaceToon = DecodeToonArea(toon, "face", settings.Toon.FaceToon, 0.001f);
            settings.Toon.MaskThreshold = ReadRange(toon, "maskThreshold", settings.Toon.MaskThreshold, 0.0f, 1.0f);
            settings.Toon.MaskSmoothness = ReadRange(toon, "maskSmoothness", settings.Toon.MaskSmoothness, 0.0f, 0.5f);
            settings.Toon.ShowAreaMask = ReadBool(toon, "showAreaMask", false) ? 1.0f : 0.0f;
        }

        if (scene.contains("lucian"))
        {
            const nlohmann::json& lucian = scene.at("lucian");
            if (!lucian.is_object())
                throw std::runtime_error("Lucian rendering settings must be an object.");
            settings.HasLucianSettings = true;
            settings.FaceSDFEnabled = ReadBool(lucian, "faceSdfEnabled", settings.FaceSDFEnabled);
            if (lucian.contains("alphaDither"))
            {
                const nlohmann::json& alphaDither = lucian.at("alphaDither");
                if (!alphaDither.is_object())
                    throw std::runtime_error("Alpha dither settings must be an object.");
                settings.AlphaDither.NearFadeEnd = ReadFloat(alphaDither, "nearFadeEnd", settings.AlphaDither.NearFadeEnd);
                settings.AlphaDither.NearFadeStart = ReadFloat(alphaDither, "nearFadeStart", settings.AlphaDither.NearFadeStart);
                settings.AlphaDither.FarFadeStart = ReadFloat(alphaDither, "farFadeStart", settings.AlphaDither.FarFadeStart);
                settings.AlphaDither.FarFadeEnd = ReadFloat(alphaDither, "farFadeEnd", settings.AlphaDither.FarFadeEnd);
                if (settings.AlphaDither.NearFadeEnd > 100.0f || settings.AlphaDither.NearFadeStart > 100.0f ||
                    settings.AlphaDither.FarFadeStart > 1000.0f || settings.AlphaDither.FarFadeEnd > 1000.0f)
                    throw std::runtime_error("Alpha dither fade distances are out of range.");
                settings.AlphaDither.DitherPatternSize = ReadRange(
                    alphaDither,
                    "ditherPatternSize",
                    settings.AlphaDither.DitherPatternSize,
                    1.0f,
                    32.0f);
                if (settings.AlphaDither.NearFadeEnd < 0.0f ||
                    settings.AlphaDither.NearFadeStart < settings.AlphaDither.NearFadeEnd ||
                    settings.AlphaDither.FarFadeStart < 0.0f ||
                    settings.AlphaDither.FarFadeEnd < settings.AlphaDither.FarFadeStart)
                    throw std::runtime_error("Alpha dither fade distances are invalid.");
            }
        }
        return settings;
    }

    Json EncodeColor(const DirectX::SimpleMath::Color& color)
    {
        return Json::array({color.x, color.y, color.z, color.w});
    }

    void EncodeToonArea(Json& toon, const char* key, const ToonAreaSettings& settings)
    {
        nlohmann::json& area = toon[key];
        area["shadowColor"] = EncodeColor(settings.ShadowColor);
        area["shadowThreshold"] = settings.ShadowThreshold;
        area["shadowSmoothness"] = settings.ShadowSmoothness;
        area["minLight"] = settings.MinLight;
    }

    void EncodeSceneSettings(Json& document, const SceneBase& scene, const LucianCharacter* lucian)
    {
        if (!document.is_object())
            throw std::runtime_error("Rendering settings must be an object.");
        if (document.contains("scenes") && !document.at("scenes").is_object())
            throw std::runtime_error("Scene rendering settings must be an object.");

        nlohmann::json& scenes = document["scenes"];
        const char* name = GetSceneNameText(scene.GetName());
        if (scenes.contains(name) && !scenes.at(name).is_object())
            throw std::runtime_error(std::string("Scene settings must be an object: ") + name + ".");

        // 既存の未知項目は維持し、現在の場面だけを更新する。
        nlohmann::json& sceneDocument = scenes[name];
        const DirectionalLightSettings& lighting = scene.GetDirectionalLight();
        nlohmann::json& lightingDocument = sceneDocument["lighting"];
        lightingDocument["ambient"] = EncodeColor(lighting.Ambient);
        lightingDocument["diffuse"] = EncodeColor(lighting.Diffuse);
        lightingDocument["direction"] = Json::array({
            lighting.Direction.x, lighting.Direction.y, lighting.Direction.z});

        const ToonSettings& settings = scene.GetToonSettings();
        nlohmann::json& toon = sceneDocument["toon"];
        EncodeToonArea(toon, "body", settings.BodyToon);
        EncodeToonArea(toon, "face", settings.FaceToon);
        toon["maskThreshold"] = settings.MaskThreshold;
        toon["maskSmoothness"] = settings.MaskSmoothness;
        toon["showAreaMask"] = settings.ShowAreaMask > 0.5f;

        if (lucian)
        {
            nlohmann::json& lucianDocument = sceneDocument["lucian"];
            lucianDocument["faceSdfEnabled"] = lucian->IsFaceSDFEnabled();
            const AlphaDitherParams& alphaDither = lucian->GetAlphaDitherParams();
            nlohmann::json& alphaDitherDocument = lucianDocument["alphaDither"];
            alphaDitherDocument["nearFadeEnd"] = alphaDither.NearFadeEnd;
            alphaDitherDocument["nearFadeStart"] = alphaDither.NearFadeStart;
            alphaDitherDocument["farFadeStart"] = alphaDither.FarFadeStart;
            alphaDitherDocument["farFadeEnd"] = alphaDither.FarFadeEnd;
            alphaDitherDocument["ditherPatternSize"] = alphaDither.DitherPatternSize;
        }

        DecodeSceneSettings(document, scene.GetName());
    }

    void ApplyLucianSettings(const SceneSettingsData& settings, LucianCharacter& lucian)
    {
        lucian.ResetShaderSettings();
        if (settings.HasLucianSettings)
        {
            lucian.SetFaceSDFEnabled(settings.FaceSDFEnabled);
            lucian.GetAlphaDitherParams() = settings.AlphaDither;
        }
    }
}

bool RenderingSettings::Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
{
    try
    {
        const std::filesystem::path path = SettingsPath();
        if (!std::filesystem::exists(path))
        {
            message = "No saved rendering settings; using V1 defaults.";
            return true;
        }
        const ShadowSettings settings = Decode(JsonFile::Load(path));
        if (!shadowPass.SetSettings(renderer, settings))
            throw std::runtime_error("Cannot apply shadow quality; previous resources preserved.");
        message = "Loaded config/rendering.json";
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettings::Save(const ShadowMapPass& shadowPass, std::string& message)
{
    try
    {
        const std::filesystem::path path = SettingsPath();
        nlohmann::json document = std::filesystem::exists(path) ? JsonFile::Load(path) : nlohmann::json::object();
        // 読み取れない元ファイルを上書きしない。他の設定項目も保持する。
        Decode(document);
        nlohmann::json& shadow = document["shadow"];
        const ShadowSettings& settings = shadowPass.GetSettings();
        shadow["enabled"] = settings.Enabled;
        shadow["quality"] = static_cast<int>(settings.Quality);
        shadow["depthBias"] = settings.DepthBias;
        shadow["strength"] = settings.Strength;
        shadow["normalOffsetScale"] = settings.NormalOffsetScale;
        shadow["ndotlCutoff"] = settings.ForcedShadowNdotLThreshold;
        shadow["pcfRadius"] = settings.PcfRadius;
        shadow["maxDistance"] = settings.MaxDistance;
        shadow["firstSplitFraction"] = settings.FirstSplitFraction;
        shadow["secondSplitFraction"] = settings.SecondSplitFraction;
        shadow["cascadeBlendFraction"] = settings.CascadeBlendFraction;
        shadow["casterMargin"] = settings.CasterMargin;
        JsonFile::Save(path, document);
        message = "Saved config/rendering.json";
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettings::LoadSceneSettings(SceneBase& scene, std::string& message, LucianCharacter* lucian)
{
    try
    {
        const std::filesystem::path path = SettingsPath();
        const nlohmann::json document = std::filesystem::exists(path) ? JsonFile::Load(path) : Json::object();
        SceneSettingsData defaults;
        defaults.Lighting = scene.GetDirectionalLight();
        defaults.Toon = scene.GetToonSettings();
        const SceneSettingsData settings = DecodeSceneSettings(document, scene.GetName(), defaults);

        scene.GetDirectionalLight() = settings.Lighting;
        scene.GetToonSettings() = settings.Toon;
        if (lucian) ApplyLucianSettings(settings, *lucian);

        message = std::filesystem::exists(path)
            ? std::string("Loaded ") + GetSceneNameText(scene.GetName()) + " rendering settings."
            : "No saved scene rendering settings; using defaults.";
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

bool RenderingSettings::SaveSceneSettings(const SceneBase& scene, std::string& message, const LucianCharacter* lucian)
{
    try
    {
        const std::filesystem::path path = SettingsPath();
        nlohmann::json document = std::filesystem::exists(path) ? JsonFile::Load(path) : Json::object();
        Decode(document);
        DecodeSceneSettings(document, scene.GetName());
        EncodeSceneSettings(document, scene, lucian);
        JsonFile::Save(path, document);
        message = std::string("Saved ") + GetSceneNameText(scene.GetName()) +
            " rendering settings to config/rendering.json";
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

void RenderingSettings::ResetSceneSettings(SceneBase& scene, LucianCharacter* lucian)
{
    scene.GetDirectionalLight() = DirectionalLightSettings{};
    scene.GetToonSettings() = ToonSettings{};
    if (lucian) lucian->ResetShaderSettings();
}

bool RenderingSettings::LoadLucianSettings(SceneName sceneName, LucianCharacter& lucian, std::string& message)
{
    try
    {
        const std::filesystem::path path = SettingsPath();
        const nlohmann::json document = std::filesystem::exists(path) ? JsonFile::Load(path) : Json::object();
        const SceneSettingsData settings = DecodeSceneSettings(document, sceneName);
        ApplyLucianSettings(settings, lucian);
        message = std::string("Loaded ") + GetSceneNameText(sceneName) + " Lucian rendering settings.";
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
