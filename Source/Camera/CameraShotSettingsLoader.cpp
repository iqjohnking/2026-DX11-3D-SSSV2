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
            "holdSeconds", "holdUntilActionEnd", "holdThroughRun", "rollDegrees", "fieldOfViewReduction",
            "targetFocus", "isRealTime", "isBlendedFromZero", "characterRelative", "shake"};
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
            if (entry.contains("characterRelative"))
            {
                const auto& view = JsonData::Object(entry, "characterRelative", shotContext);
                const std::string path = shotContext + ".characterRelative";
                if (view.contains("direction"))
                {
                    JsonData::CheckKeys(view, {"distance", "height", "lookAtHeight", "fieldOfViewDegrees",
                        "direction", "axisAngleDegrees", "targetRatio"}, true, path);
                }
                else
                {
                    JsonData::CheckKeys(view, {"distance", "height", "lookAtHeight", "fieldOfViewDegrees"}, true, path);
                }
                auto& relative = shot.CharacterRelative.emplace();
                JsonData::ReadPositive(view, "distance", relative.Distance, path);
                JsonData::Read(view, "height", relative.Height, path);
                JsonData::Read(view, "lookAtHeight", relative.LookAtHeight, path);
                JsonData::ReadPositive(view, "fieldOfViewDegrees", relative.FieldOfViewDegrees, path);
                std::string direction = "CurrentCamera";
                JsonData::Read(view, "direction", direction, path);
                if (direction != "CurrentCamera" && direction != "TargetAxis")
                {
                    JsonData::Fail(path + ".direction", "expected CurrentCamera or TargetAxis.");
                }
                relative.IsTargetAxisEnabled = direction == "TargetAxis";
                JsonData::ReadNonNegative(view, "axisAngleDegrees", relative.AxisAngleDegrees, path);
                JsonData::ReadNonNegative(view, "targetRatio", relative.TargetRatio, path);
                if (relative.AxisAngleDegrees > 90.0f)
                {
                    JsonData::Fail(path + ".axisAngleDegrees", "must be at most 90.");
                }
                if (relative.TargetRatio > 1.0f)
                {
                    JsonData::Fail(path + ".targetRatio", "must be at most 1.");
                }
                if (relative.Distance < 0.01f)
                {
                    JsonData::Fail(path + ".distance", "must be at least 0.01.");
                }
                if (relative.FieldOfViewDegrees < 1.0f || relative.FieldOfViewDegrees > 169.0f)
                {
                    JsonData::Fail(path + ".fieldOfViewDegrees", "must be between 1 and 169.");
                }
            }
            if (entry.contains("shake"))
            {
                const auto& shake = JsonData::Object(entry, "shake", shotContext);
                const std::string path = shotContext + ".shake";
                JsonData::CheckKeys(shake, {"amplitudeDegrees", "durationSeconds", "cycles"}, true, path);
                JsonData::ReadNonNegative(shake, "amplitudeDegrees", shot.Shake.AmplitudeDegrees, path);
                JsonData::ReadNonNegative(shake, "durationSeconds", shot.Shake.DurationSeconds, path);
                JsonData::ReadNonNegative(shake, "cycles", shot.Shake.Cycles, path);
                if (shot.Shake.AmplitudeDegrees > 89.0f)
                {
                    JsonData::Fail(path + ".amplitudeDegrees", "must be at most 89.");
                }
            }
            JsonData::Read(entry, "positionOffset", shot.Offset.Position, shotContext);
            JsonData::Read(entry, "lookAtOffset", shot.Offset.LookAt, shotContext);
            JsonData::Read(entry, "armLengthOffset", shot.Offset.ArmLength, shotContext);
            JsonData::Read(entry, "fieldOfViewOffsetDegrees", shot.Offset.FieldOfViewDegrees, shotContext);
            JsonData::Read(entry, "yawOffsetDegrees", shot.Offset.YawDegrees, shotContext);
            JsonData::Read(entry, "pitchOffsetDegrees", shot.Offset.PitchDegrees, shotContext);
            JsonData::Read(entry, "rollDegrees", shot.Offset.RollDegrees, shotContext);
            JsonData::ReadNonNegative(entry, "fieldOfViewReduction", shot.Offset.FieldOfViewReduction, shotContext);
            JsonData::ReadNonNegative(entry, "targetFocus", shot.Offset.TargetFocus, shotContext);
            JsonData::Read(entry, "isRealTime", shot.IsRealTime, shotContext);
            JsonData::Read(entry, "isBlendedFromZero", shot.IsBlendedFromZero, shotContext);
            if (std::abs(shot.Offset.RollDegrees) > 180.0f)
            {
                JsonData::Fail(shotContext + ".rollDegrees", "must be between -180 and 180.");
            }
            if (shot.Offset.FieldOfViewReduction > 0.9f)
            {
                JsonData::Fail(shotContext + ".fieldOfViewReduction", "must be at most 0.9.");
            }
            if (shot.Offset.TargetFocus > 1.0f)
            {
                JsonData::Fail(shotContext + ".targetFocus", "must be at most 1.");
            }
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
            if (shot.CharacterRelative.has_value())
            {
                const auto& view = *shot.CharacterRelative;
                shots[name]["characterRelative"] = {
                    {"distance", JsonData::Number(view.Distance)},
                    {"height", JsonData::Number(view.Height)},
                    {"lookAtHeight", JsonData::Number(view.LookAtHeight)},
                    {"fieldOfViewDegrees", JsonData::Number(view.FieldOfViewDegrees)},
                    {"direction", view.IsTargetAxisEnabled ? "TargetAxis" : "CurrentCamera"},
                    {"axisAngleDegrees", JsonData::Number(view.AxisAngleDegrees)},
                    {"targetRatio", JsonData::Number(view.TargetRatio)}};
            }
            if (shot.Shake.AmplitudeDegrees != 0.0f || shot.Shake.DurationSeconds != 0.0f || shot.Shake.Cycles != 0.0f)
            {
                shots[name]["shake"] = {
                    {"amplitudeDegrees", JsonData::Number(shot.Shake.AmplitudeDegrees)},
                    {"durationSeconds", JsonData::Number(shot.Shake.DurationSeconds)},
                    {"cycles", JsonData::Number(shot.Shake.Cycles)}};
            }
            if (offset.RollDegrees != 0.0f)
            {
                shots[name]["rollDegrees"] = JsonData::Number(offset.RollDegrees);
            }
            if (offset.FieldOfViewReduction != 0.0f)
            {
                shots[name]["fieldOfViewReduction"] = JsonData::Number(offset.FieldOfViewReduction);
            }
            if (offset.TargetFocus != 0.0f)
            {
                shots[name]["targetFocus"] = JsonData::Number(offset.TargetFocus);
            }
            if (shot.IsRealTime)
            {
                shots[name]["isRealTime"] = true;
            }
            if (shot.IsBlendedFromZero)
            {
                shots[name]["isBlendedFromZero"] = true;
            }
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
