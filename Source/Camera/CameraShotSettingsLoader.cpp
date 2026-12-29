#include "Camera/CameraShotSettingsLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <span>

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#include "Object/Character/CharacterEvent.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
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

#if defined(_DEBUG)
    using OrderedJson = nlohmann::ordered_json;

    // 運鏡をイベントから名前で参照する設定ファイル。
    struct EventFile
    {
        const char* Path;
        const char* Defaults;
        const char* Section;
    };
    constexpr std::array<EventFile, 2> kEventFiles = {{
        {LucianDataLoader::kCharacterPath, "actionDefaults", "actions"},
        {EnemyRobotDataLoader::kAnimationPath, "defaults", "animations"},
    }};

    // 運鏡のイベントごとに visit(動作名, イベント, 運鏡名) を呼ぶ。
    template <typename Visit>
    void VisitShotEvents(OrderedJson& document, const EventFile& file, Visit visit)
    {
        const auto visitEvents = [&](const std::string& action, OrderedJson& entry)
        {
            if (!entry.contains("events")) return;
            for (OrderedJson& event : entry.at("events"))
            {
                const std::string name = event.at("name").get<std::string>();
                if (CharacterEvent::GetKind(name) != CharacterEvent::Kind::Shot) continue;
                visit(action, event, std::string(CharacterEvent::Resource(name)));
            }
        };
        visitEvents(file.Defaults, document.at(file.Defaults));
        for (auto& [action, entry] : document.at(file.Section).items())
        {
            visitEvents(action, entry);
        }
    }

    // 参照先がなくなる保存を止める。
    void CheckReferences(const CameraShotPresets& presets)
    {
        for (const EventFile& file : kEventFiles)
        {
            OrderedJson document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(file.Path));
            VisitShotEvents(document, file, [&](const std::string& action, const OrderedJson&, const std::string& shot)
            {
                if (!presets.contains(shot))
                {
                    JsonData::Fail(shot, std::string("still used by ") + file.Path + " (" + action + ").");
                }
            });
        }
    }

    void RenameReferences(const std::map<std::string, std::string>& renames)
    {
        for (const EventFile& file : kEventFiles)
        {
            const auto path = AssetPath::ResolveFilePath(file.Path);
            OrderedJson document = JsonFile::LoadOrdered(path);
            bool isChanged = false;
            VisitShotEvents(document, file, [&](const std::string&, OrderedJson& event, const std::string& shot)
            {
                const auto renamed = renames.find(shot);
                if (renamed == renames.end()) return;
                event["name"] = std::string(CharacterEvent::kShot) + renamed->second;
                isChanged = true;
            });
            if (isChanged) JsonFile::Save(path, document);
        }
    }

    void WritePresets(const std::filesystem::path& path, OrderedJson& document, const CameraShotPresets& presets)
    {
        OrderedJson& shots = document["cameraShots"];
        shots = OrderedJson::object();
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
    }
#endif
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
bool CameraShotSettingsLoader::Save(const CameraShotPresets& presets, const std::map<std::string, std::string>& renames, std::string& error)
{
    error.clear();
    try
    {
        const auto path = AssetPath::ResolveFilePath(kPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        const CameraShotPresets original = Decode(document);
        // 参照を書き換え終えるまで旧名も残し、途中で失敗しても参照先がなくならないようにする。
        CameraShotPresets transitional = presets;
        for (const auto& [oldName, newName] : renames)
        {
            const auto shot = original.find(oldName);
            if (shot != original.end()) transitional.insert(*shot);
        }
        if (std::any_of(original.begin(), original.end(), [&](const auto& item) { return !transitional.contains(item.first); }))
        {
            CheckReferences(transitional);
        }
        if (!renames.empty())
        {
            WritePresets(path, document, transitional);
            RenameReferences(renames);
        }
        WritePresets(path, document, presets);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool CameraShotSettingsLoader::FindUsers(const std::string& name, std::vector<std::string>& users, std::string& error)
{
    error.clear();
    users.clear();
    try
    {
        for (const EventFile& file : kEventFiles)
        {
            OrderedJson document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(file.Path));
            VisitShotEvents(document, file, [&](const std::string& action, const OrderedJson&, const std::string& shot)
            {
                if (shot == name) users.push_back(std::string(file.Path) + " (" + action + ")");
            });
        }
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
