#include "Camera/CameraShotSettingsLoader.h"

#include <array>
#include <cmath>
#include <span>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

namespace
{
    CameraShotPresets Decode(const nlohmann::json& document)
    {
        const std::string context = CameraShotSettingsLoader::kPath;
        JsonData::RequireFormatVersion(document, 1, context);
        JsonData::CheckKeys(document, {"formatVersion", "cameraShots"}, true, context);
        CameraShotPresets result;
        const auto& shots = JsonData::Object(document, "cameraShots", context);
        const std::string shotsContext = context + ".cameraShots";
        constexpr std::array kShotKeys = {"positionOffset", "lookAtOffset", "armLengthOffset", "fieldOfViewOffsetDegrees",
            "yawOffsetDegrees", "pitchOffsetDegrees", "blendInSeconds", "blendOutSeconds",
            "holdSeconds", "holdUntilActionEnd", "holdThroughRun"};
        const std::span<const char* const> requiredKeys = std::span(kShotKeys).first<8>();
        for (const auto& [name, entry] : shots.items())
        {
            if (name.empty()) JsonData::Fail(shotsContext, "empty preset name.");
            const std::string shotContext = shotsContext + "." + name;
            JsonData::CheckKeys(entry, kShotKeys, false, shotContext);
            for (const char* key : requiredKeys)
            {
                if (!entry.contains(key))
                {
                    JsonData::Fail(shotContext, std::string("\"") + key + "\" is missing.");
                }
            }
            CameraShotSettings shot;
            JsonData::Read(entry, "positionOffset", shot.Offset.Position, shotContext);
            JsonData::Read(entry, "lookAtOffset", shot.Offset.LookAt, shotContext);
            JsonData::Read(entry, "armLengthOffset", shot.Offset.ArmLength, shotContext);
            JsonData::Read(entry, "fieldOfViewOffsetDegrees", shot.Offset.FieldOfViewDegrees, shotContext);
            JsonData::Read(entry, "yawOffsetDegrees", shot.Offset.YawDegrees, shotContext);
            JsonData::Read(entry, "pitchOffsetDegrees", shot.Offset.PitchDegrees, shotContext);
            JsonData::ReadNonNegative(entry, "blendInSeconds", shot.BlendInSeconds, shotContext);
            JsonData::Read(entry, "holdUntilActionEnd", shot.IsHeldUntilActionEnd, shotContext);
            JsonData::Read(entry, "holdThroughRun", shot.IsHeldThroughRun, shotContext);
            const bool isTimed = !shot.IsHeldUntilActionEnd && !shot.IsHeldThroughRun;
            if (isTimed && !entry.contains("holdSeconds"))
            {
                JsonData::Fail(shotContext, "\"holdSeconds\" is missing.");
            }
            float holdSeconds = 0.0f;
            JsonData::ReadNonNegative(entry, "holdSeconds", holdSeconds, shotContext);
            if (isTimed)
            {
                shot.HoldSeconds = holdSeconds;
            }
            JsonData::ReadNonNegative(entry, "blendOutSeconds", shot.BlendOutSeconds, shotContext);
            if (std::abs(shot.Offset.FieldOfViewDegrees) >= 170.0f)
            {
                JsonData::Fail(shotContext + ".fieldOfViewOffsetDegrees", "must be between -170 and 170.");
            }
            if (std::abs(shot.Offset.PitchDegrees) >= 89.0f)
            {
                JsonData::Fail(shotContext + ".pitchOffsetDegrees", "must be between -89 and 89.");
            }
            result[name] = shot;
        }
        return result;
    }
}

bool CameraShotSettingsLoader::Load(CameraShotPresets& presets, std::string& error)
{
    error.clear();
    try
    {
        presets = Decode(JsonData::LoadAsset(kPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
bool CameraShotSettingsLoader::Save(const CameraShotPresets& presets, std::string& error)
{
    error.clear();
    try
    {
        const auto path = AssetPath::ResolveFilePath(kPath);
        nlohmann::ordered_json document = JsonFile::LoadOrdered(path);
        nlohmann::ordered_json& shots = document["cameraShots"];
        shots = nlohmann::ordered_json::object();
        for (const auto& [name, shot] : presets)
        {
            const CameraShotOffset& offset = shot.Offset;
            shots[name] = {
                {"positionOffset", {JsonData::Number(offset.Position.x), JsonData::Number(offset.Position.y), JsonData::Number(offset.Position.z)}},
                {"lookAtOffset", {JsonData::Number(offset.LookAt.x), JsonData::Number(offset.LookAt.y), JsonData::Number(offset.LookAt.z)}},
                {"armLengthOffset", JsonData::Number(offset.ArmLength)},
                {"fieldOfViewOffsetDegrees", JsonData::Number(offset.FieldOfViewDegrees)},
                {"yawOffsetDegrees", JsonData::Number(offset.YawDegrees)},
                {"pitchOffsetDegrees", JsonData::Number(offset.PitchDegrees)},
                {"blendInSeconds", JsonData::Number(shot.BlendInSeconds)},
                {"blendOutSeconds", JsonData::Number(shot.BlendOutSeconds)}};
            if (shot.IsHeldUntilActionEnd)
            {
                shots[name]["holdUntilActionEnd"] = true;
            }
            if (shot.IsHeldThroughRun)
            {
                shots[name]["holdThroughRun"] = true;
            }
            if (!shot.IsHeldUntilActionEnd && !shot.IsHeldThroughRun)
            {
                shots[name]["holdSeconds"] = JsonData::Number(shot.HoldSeconds);
            }
        }
        Decode(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
