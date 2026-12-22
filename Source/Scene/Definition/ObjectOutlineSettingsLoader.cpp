#include "Scene/Definition/ObjectOutlineSettingsLoader.h"

#include <array>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Core/EnumTable.h"
#include "File/JsonData.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

namespace
{
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;

    // 物件の種類と、rendering.json の outline 内の鍵名。
    struct OutlineTypeKey
    {
        SceneObjectType Type;
        const char* Key;
    };
    constexpr OutlineTypeKey kOutlineTypeKeys[] =
    {
        {SceneObjectType::StageGround, "stageGround"},
        {SceneObjectType::StagePlatform, "stagePlatform"},
        {SceneObjectType::StageRamp, "stageRamp"},
        {SceneObjectType::StageCylinder, "stageCylinder"},
        {SceneObjectType::Lucian, "lucian"},
        {SceneObjectType::EnemyRobot, "enemyRobot"},
        {SceneObjectType::EnemyRobotRanged, "enemyRobotRanged"},
        {SceneObjectType::Goal, "goal"},
        {SceneObjectType::StageBuilding, "stageBuilding"},
        {SceneObjectType::StageDoor, "stageDoor"},
        {SceneObjectType::EnemyRobotFlying, "enemyRobotFlying"},
        {SceneObjectType::Checkpoint, "checkpoint"},
        {SceneObjectType::EnemyRobotBoss, "enemyRobotBoss"},
    };
    static_assert(std::size(kOutlineTypeKeys) == kSceneObjectTypeCount, "kOutlineTypeKeys must list every SceneObjectType.");
    static_assert(EnumTable::HasUniqueValues(kOutlineTypeKeys, &OutlineTypeKey::Type), "kOutlineTypeKeys must not repeat a SceneObjectType.");

    struct OutlineEntry
    {
        const char* Key;
        OutlineSettings* Settings;
    };

    // 種類ごとの設定に、剣とドローンを加えた一覧。settings を借用する。
    std::array<OutlineEntry, kSceneObjectTypeCount + 2> OutlineEntries(ObjectOutlineSettings& settings)
    {
        std::array<OutlineEntry, kSceneObjectTypeCount + 2> entries{};
        std::size_t count = 0;
        for (const auto& [type, key] : kOutlineTypeKeys)
        {
            entries[count++] = {key, &settings.Get(type)};
        }
        entries[count++] = {"lucianSword", &settings.LucianSword};
        entries[count++] = {"lucianDrone", &settings.LucianDrone};
        return entries;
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

    ObjectOutlineSettings DecodeOutline(const Json& document, OutlineSettings& outDefaults)
    {
        const std::string context = std::string(RenderingSettingsLoader::kPath) + ".outline";
        const Json& outline = JsonData::Object(document, "outline", RenderingSettingsLoader::kPath);
        ObjectOutlineSettings settings;
        const auto entries = OutlineEntries(settings);
        std::vector<const char*> keys{"defaults"};
        for (const OutlineEntry& entry : entries)
        {
            keys.push_back(entry.Key);
        }
        JsonData::CheckKeys(outline, keys, false, context);
        outDefaults = DecodeOutlineValues(JsonData::Object(outline, "defaults", context), OutlineSettings{}, true,
            context + ".defaults");
        for (const auto& [key, value] : entries)
        {
            *value = (outline.contains(key))
                ? DecodeOutlineValues(outline.at(key), outDefaults, false, context + "." + key) : outDefaults;
        }
        if (!outline.contains("stageDoor"))
        {
            settings.Get(SceneObjectType::StageDoor) = settings.Get(SceneObjectType::StagePlatform);
        }
        return settings;
    }
}

ObjectOutlineSettings ObjectOutlineSettingsLoader::Read(const nlohmann::json& document)
{
    OutlineSettings defaults;
    return DecodeOutline(document, defaults);
}

bool ObjectOutlineSettingsLoader::Load(ObjectOutlineSettings& settings, std::string& message)
{
    ObjectOutlineSettings loaded;
    if (!RenderingSettingsLoader::LoadSections([&loaded](const nlohmann::json& document) { loaded = Read(document); }, message))
    {
        return false;
    }
    settings = loaded;
    message = std::string("Loaded outlines: ") + RenderingSettingsLoader::kPath;
    return true;
}

#if defined(_DEBUG)
void ObjectOutlineSettingsLoader::Write(nlohmann::ordered_json& document, const ObjectOutlineSettings& settings)
{
    OutlineSettings defaults;
    DecodeOutline(Json(document), defaults);
    OrderedJson& outline = document["outline"];
    ObjectOutlineSettings values = settings;
    for (const OutlineEntry& entry : OutlineEntries(values))
    {
        const OutlineSettings& value = *entry.Settings;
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
            outline.erase(entry.Key);
        }
        else
        {
            outline[entry.Key] = std::move(difference);
        }
    }
}
#endif
