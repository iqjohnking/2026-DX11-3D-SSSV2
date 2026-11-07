#include "Camera/CameraInteractionSettingsLoader.h"

#include "Camera/CameraInteractionSettings.h"

#include "File/JsonData.h"

#include "Graphics/Material/AlphaDitherParams.h"

using Json = nlohmann::json;

namespace
{
    void RequireKey(const Json& object, const char* key, const std::string& context)
    {
        if (!object.contains(key))
        {
            JsonData::Fail(context + "." + key, "is required.");
        }
    }
}

namespace CameraInteractionSettingsLoader
{
    void Read(const Json& object, CameraInteractionSettings& settings, const std::string& context)
    {
        JsonData::CheckKeys(object, {"collisionEnabled", "occlusionFadeEnabled", "nearFadeEnabled", "farFadeEnabled",
            "nearFadeEnd", "nearFadeStart", "farFadeStart", "farFadeEnd"}, false, context);
        RequireKey(object, "collisionEnabled", context);
        RequireKey(object, "occlusionFadeEnabled", context);
        RequireKey(object, "nearFadeEnabled", context);
        RequireKey(object, "farFadeEnabled", context);
        JsonData::Read(object, "collisionEnabled", settings.IsCollisionEnabled, context);
        JsonData::Read(object, "occlusionFadeEnabled", settings.IsOcclusionFadeEnabled, context);
        JsonData::Read(object, "nearFadeEnabled", settings.IsNearFadeEnabled, context);
        JsonData::Read(object, "farFadeEnabled", settings.IsFarFadeEnabled, context);

        if (object.contains("nearFadeEnd") != object.contains("nearFadeStart"))
        {
            JsonData::Fail(context, "nearFadeEnd and nearFadeStart must be specified together.");
        }
        if (object.contains("farFadeStart") != object.contains("farFadeEnd"))
        {
            JsonData::Fail(context, "farFadeStart and farFadeEnd must be specified together.");
        }
        if (object.contains("nearFadeEnd"))
        {
            float end = 0.0f;
            float start = 0.0f;
            JsonData::Read(object, "nearFadeEnd", end, context);
            JsonData::Read(object, "nearFadeStart", start, context);
            if (!IsValidNearFade(end, start))
            {
                JsonData::Fail(context, "near fade distances are invalid.");
            }
            settings.NearFadeEnd = end;
            settings.NearFadeStart = start;
        }
        if (object.contains("farFadeStart"))
        {
            float start = 0.0f;
            float end = 0.0f;
            JsonData::Read(object, "farFadeStart", start, context);
            JsonData::Read(object, "farFadeEnd", end, context);
            if (!IsValidFarFade(start, end))
            {
                JsonData::Fail(context, "far fade distances are invalid.");
            }
            settings.FarFadeStart = start;
            settings.FarFadeEnd = end;
        }
    }

#if defined(_DEBUG)
    void Write(nlohmann::ordered_json& object, const CameraInteractionSettings& settings)
    {
        object["collisionEnabled"] = settings.IsCollisionEnabled;
        object["occlusionFadeEnabled"] = settings.IsOcclusionFadeEnabled;
        object["nearFadeEnabled"] = settings.IsNearFadeEnabled;
        object["farFadeEnabled"] = settings.IsFarFadeEnabled;
        if (settings.NearFadeEnd && settings.NearFadeStart)
        {
            object["nearFadeEnd"] = JsonData::Number(*settings.NearFadeEnd);
            object["nearFadeStart"] = JsonData::Number(*settings.NearFadeStart);
        }
        if (settings.FarFadeStart && settings.FarFadeEnd)
        {
            object["farFadeStart"] = JsonData::Number(*settings.FarFadeStart);
            object["farFadeEnd"] = JsonData::Number(*settings.FarFadeEnd);
        }
    }
#endif
}
