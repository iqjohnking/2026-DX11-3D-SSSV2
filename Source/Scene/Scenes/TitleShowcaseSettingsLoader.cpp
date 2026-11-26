#include "Scene/Scenes/TitleShowcaseSettingsLoader.h"

#include "File/JsonData.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"

bool TitleShowcaseSettingsLoader::Load(TitleShowcaseSettings& outSettings, std::string& error)
{
    const std::string path = kPath;
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::RequireFormatVersion(document, 3, path);
        JsonData::CheckKeys(document, {"formatVersion", "stagePath", "overlayTexture", "overlayArtworkHeightRatio", "backgroundMusic", "openingFadeInSeconds", "timeScale",
            "fadeInSeconds", "fadeOutSeconds", "minShowSeconds", "maxShowSeconds", "holdSeconds",
            "cameraDistance", "pitchDegrees", "fieldOfViewDegrees", "orbitDegreesPerSecond", "targetOffset",
            "lightDirection", "lightRotationDegreesPerSecond", "initialPaletteIndex", "palettes", "shadowThreshold", "outline", "performances"}, true, path);
        TitleShowcaseSettings settings;
        JsonData::Read(document, "stagePath", settings.StagePath, path);
        JsonData::Read(document, "overlayTexture", settings.OverlayTexture, path);
        JsonData::ReadPositive(document, "overlayArtworkHeightRatio", settings.OverlayArtworkHeightRatio, path);
        if (settings.OverlayArtworkHeightRatio > 1.0f)
        {
            JsonData::Fail(path + ".overlayArtworkHeightRatio", "must not exceed 1.");
        }
        JsonData::Read(document, "backgroundMusic", settings.BackgroundMusic, path);
        if (settings.BackgroundMusic.empty()) JsonData::Fail(path + ".backgroundMusic", "must not be empty.");
        JsonData::ReadPositive(document, "openingFadeInSeconds", settings.OpeningFadeInSeconds, path);
        if (settings.StagePath.empty()) JsonData::Fail(path + ".stagePath", "must not be empty.");
        if (settings.OverlayTexture.empty()) JsonData::Fail(path + ".overlayTexture", "must not be empty.");
        JsonData::ReadPositive(document, "timeScale", settings.TimeScale, path);
        JsonData::ReadPositive(document, "fadeInSeconds", settings.FadeInSeconds, path);
        JsonData::ReadPositive(document, "fadeOutSeconds", settings.FadeOutSeconds, path);
        JsonData::ReadNonNegative(document, "minShowSeconds", settings.MinShowSeconds, path);
        JsonData::ReadPositive(document, "maxShowSeconds", settings.MaxShowSeconds, path);
        JsonData::ReadNonNegative(document, "holdSeconds", settings.HoldSeconds, path);
        if (settings.MaxShowSeconds <= settings.MinShowSeconds)
        {
            JsonData::Fail(path + ".maxShowSeconds", "must exceed minShowSeconds.");
        }
        JsonData::ReadPositive(document, "cameraDistance", settings.CameraDistance, path);
        JsonData::Read(document, "pitchDegrees", settings.PitchDegrees, path);
        if (settings.PitchDegrees <= -89.0f || settings.PitchDegrees >= 89.0f)
        {
            JsonData::Fail(path + ".pitchDegrees", "must be between -89 and 89.");
        }
        JsonData::ReadPositive(document, "fieldOfViewDegrees", settings.FieldOfViewDegrees, path);
        if (settings.FieldOfViewDegrees >= 179.0f)
        {
            JsonData::Fail(path + ".fieldOfViewDegrees", "must be less than 179.");
        }
        JsonData::Read(document, "orbitDegreesPerSecond", settings.OrbitDegreesPerSecond, path);
        JsonData::Read(document, "targetOffset", settings.TargetOffset, path);
        JsonData::Read(document, "lightDirection", settings.LightDirection, path);
        if (settings.LightDirection.LengthSquared() < 1.0e-8f)
        {
            JsonData::Fail(path + ".lightDirection", "must not be zero.");
        }
        JsonData::ReadPositive(document, "lightRotationDegreesPerSecond", settings.LightRotationDegreesPerSecond, path);
        JsonData::Read(document, "initialPaletteIndex", settings.InitialPaletteIndex, path);
        const nlohmann::json& palettes = document.at("palettes");
        if (!palettes.is_array() || palettes.empty())
        {
            JsonData::Fail(path + ".palettes", "expected a nonempty array.");
        }
        for (std::size_t i = 0; i < palettes.size(); ++i)
        {
            const std::string context = path + ".palettes[" + std::to_string(i) + "]";
            const nlohmann::json& palette = palettes.at(i);
            JsonData::CheckKeys(palette, {"name", "lightColor", "shadowColor", "outlineColor"}, true, context);
            TitleShowcaseSettings::Palette entry;
            JsonData::Read(palette, "name", entry.Name, context);
            if (entry.Name.empty()) JsonData::Fail(context + ".name", "must not be empty.");
            JsonData::ReadColor01(palette, "lightColor", entry.LightColor, context);
            JsonData::ReadColor01(palette, "shadowColor", entry.ShadowColor, context);
            JsonData::ReadColor01(palette, "outlineColor", entry.OutlineColor, context);
            settings.Palettes.push_back(std::move(entry));
        }
        if (settings.InitialPaletteIndex < 0 || static_cast<std::size_t>(settings.InitialPaletteIndex) >= settings.Palettes.size())
        {
            JsonData::Fail(path + ".initialPaletteIndex", "must select an existing palette.");
        }
        JsonData::Read(document, "shadowThreshold", settings.ShadowThreshold, path);
        if (settings.ShadowThreshold < 0.0f || settings.ShadowThreshold > 1.0f)
        {
            JsonData::Fail(path + ".shadowThreshold", "must be between 0 and 1.");
        }
        const std::string outlinePath = path + ".outline";
        const nlohmann::json& outline = JsonData::Object(document, "outline", path);
        JsonData::CheckKeys(outline, {"expansion"}, true, outlinePath);
        settings.Outline.IsEnabled = true;
        JsonData::ReadPositive(outline, "expansion", settings.Outline.NearExpansion, outlinePath);
        settings.Outline.FarExpansion = settings.Outline.NearExpansion;
        const nlohmann::json& performances = document.at("performances");
        if (!performances.is_array() || performances.empty())
        {
            JsonData::Fail(path + ".performances", "expected a nonempty array.");
        }
        for (std::size_t i = 0; i < performances.size(); ++i)
        {
            const std::string context = path + ".performances[" + std::to_string(i) + "]";
            const nlohmann::json& performance = performances.at(i);
            JsonData::CheckKeys(performance, {"direction", "actions"}, true, context);
            TitleShowcaseSettings::Performance entry;
            JsonData::Read(performance, "direction", entry.Direction, context);
            const nlohmann::json& sequence = performance.at("actions");
            if (!sequence.is_array() || sequence.empty()) JsonData::Fail(context + ".actions", "expected a nonempty array.");
            std::vector<LucianActionState> actions;
            for (const nlohmann::json& name : sequence)
            {
                if (!name.is_string()) JsonData::Fail(context, "expected an Action name.");
                const std::string actionName = name.get<std::string>();
                bool isFound = false;
                for (const LucianActionTable::ActionStateEntry& actionEntry : LucianActionTable::kActionStates)
                {
                    if (actionName == actionEntry.Name && actionEntry.IsTransitionTarget)
                    {
                        actions.push_back(actionEntry.ActionState);
                        isFound = true;
                        break;
                    }
                }
                if (!isFound) JsonData::Fail(context, "unknown or non-requestable Action: " + actionName);
            }
            entry.Actions = std::move(actions);
            settings.Performances.push_back(std::move(entry));
        }
        outSettings = std::move(settings);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
