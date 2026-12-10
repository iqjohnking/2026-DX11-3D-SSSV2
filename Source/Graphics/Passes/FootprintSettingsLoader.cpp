#include "Graphics/Passes/FootprintSettingsLoader.h"

#include <cmath>
#include <exception>

#include "File/AssetPath.h"
#include "File/JsonData.h"
#include "File/JsonFile.h"
#include "Graphics/Passes/FootprintSettings.h"

namespace
{
    using Json = nlohmann::json;
    constexpr const char* kContext = "assets/settings/footprints.json";

    void ReadRange(const Json& object, const char* key, float& value, float minValue, float maxValue, const std::string& context)
    {
        JsonData::Read(object, key, value, context);
        if (!std::isfinite(value) || value < minValue || value > maxValue)
        {
            JsonData::Fail(context + "." + key, "must be within " + std::to_string(minValue) + ".." + std::to_string(maxValue) + ".");
        }
    }

    // hasStepSpacing が false の種類（足音で押す主役）は stepSpacing を書かない。
    FootprintStepSettings ReadStep(const Json& document, const char* key, bool hasStepSpacing)
    {
        const std::string context = std::string(kContext) + "." + key;
        const Json& object = JsonData::Object(document, key, kContext);
        if (hasStepSpacing)
        {
            JsonData::CheckKeys(object, {"radius", "strength", "stepSpacing", "walkSpeed", "walkLead", "slideSpeed", "slideRadius",
                "slideSpacing", "landingScale"}, true, context);
        }
        else
        {
            JsonData::CheckKeys(object, {"radius", "strength", "walkSpeed", "walkLead", "slideSpeed", "slideRadius",
                "slideSpacing", "landingScale"}, true, context);
        }
        FootprintStepSettings settings;
        ReadRange(object, "radius", settings.Radius, 0.02f, 2.0f, context);
        ReadRange(object, "strength", settings.Strength, 0.0f, 1.0f, context);
        if (hasStepSpacing)
        {
            ReadRange(object, "stepSpacing", settings.StepSpacing, 0.05f, 5.0f, context);
        }
        ReadRange(object, "walkSpeed", settings.WalkSpeed, 0.0f, 100.0f, context);
        ReadRange(object, "walkLead", settings.WalkLead, 0.0f, 2.0f, context);
        ReadRange(object, "slideSpeed", settings.SlideSpeed, 0.0f, 100.0f, context);
        ReadRange(object, "slideRadius", settings.SlideRadius, 0.02f, 2.0f, context);
        ReadRange(object, "slideSpacing", settings.SlideSpacing, 0.02f, 5.0f, context);
        ReadRange(object, "landingScale", settings.LandingScale, 0.0f, 5.0f, context);
        return settings;
    }
}

bool FootprintSettingsLoader::Load(FootprintSettings& outSettings, std::string& message)
{
    try
    {
        const Json document = JsonData::LoadAsset("assets/settings/footprints.json");
        JsonData::RequireFormatVersion(document, 1, kContext);
        JsonData::CheckKeys(document, {"formatVersion", "windowSize", "fadeSeconds", "depth", "rimHeight", "darken", "player", "enemy"},
            true, kContext);
        FootprintSettings settings;
        settings.IsEnabled = true;
        ReadRange(document, "windowSize", settings.WindowSize, 4.0f, 200.0f, kContext);
        // 足跡は長く残さない（30 秒まで）。
        ReadRange(document, "fadeSeconds", settings.FadeSeconds, 0.5f, 30.0f, kContext);
        ReadRange(document, "depth", settings.Depth, 0.0f, 0.5f, kContext);
        ReadRange(document, "rimHeight", settings.RimHeight, 0.0f, 0.5f, kContext);
        ReadRange(document, "darken", settings.Darken, 0.0f, 1.0f, kContext);
        settings.Player = ReadStep(document, "player", false);
        settings.Enemy = ReadStep(document, "enemy", true);
        outSettings = settings;
        message = std::string("Loaded ") + kContext;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}

#if defined(_DEBUG)
bool FootprintSettingsLoader::SaveLook(const FootprintSettings& settings, std::string& message)
{
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath("assets/settings/footprints.json");
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        document["depth"] = JsonData::Number(settings.Depth);
        document["rimHeight"] = JsonData::Number(settings.RimHeight);
        document["darken"] = JsonData::Number(settings.Darken);
        for (const auto& [key, step] : {std::pair{"player", &settings.Player}, std::pair{"enemy", &settings.Enemy}})
        {
            document[key]["radius"] = JsonData::Number(step->Radius);
            document[key]["slideRadius"] = JsonData::Number(step->SlideRadius);
            document[key]["landingScale"] = JsonData::Number(step->LandingScale);
        }
        JsonFile::Save(path, document);
        message = std::string("Saved ") + kContext;
        return true;
    }
    catch (const std::exception& error)
    {
        message = error.what();
        return false;
    }
}
#endif
