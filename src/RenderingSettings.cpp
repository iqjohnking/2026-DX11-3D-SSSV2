#include "RenderingSettings.h"

#include <filesystem>
#include <stdexcept>
#include "JsonFile.h"
#include "ResourceManager.h"
#include "ShadowMapPass.h"

namespace
{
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
        const auto& shadow = document.at("shadow");
        if (!shadow.is_object()) throw std::runtime_error("Shadow settings must be an object.");
        for (const char* key : {"quality", "pcfRadius"})
        {
            if (!shadow.contains(key)) continue;
            const auto& value = shadow.at(key);
            const double maximum = std::string(key) == "quality" ? 2.0 : 3.0;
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
}

bool RenderingSettings::Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
{
    try
    {
        const auto path = SettingsPath();
        if (!std::filesystem::exists(path))
        {
            message = "No saved rendering settings; using V1 defaults.";
            return true;
        }
        const auto settings = Decode(JsonFile::Load(path));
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
        const auto path = SettingsPath();
        auto document = std::filesystem::exists(path) ? JsonFile::Load(path) : nlohmann::json::object();
        // 読み取れない元ファイルを上書きしない。他の設定項目も保持する。
        Decode(document);
        auto& shadow = document["shadow"];
        const auto& settings = shadowPass.GetSettings();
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
