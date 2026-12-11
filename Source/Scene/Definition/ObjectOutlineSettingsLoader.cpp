#include "Scene/Definition/ObjectOutlineSettingsLoader.h"

#include <array>
#include <stdexcept>
#include <utility>

#include "File/JsonData.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

namespace
{
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;

    // rendering.json の outline 内の鍵名。OutlineEntries と同じ順。
    constexpr std::array<const char*, kSceneObjectTypeCount + 2> kOutlineTypeKeys{
        "stageGround", "stagePlatform", "stageRamp", "stageCylinder", "lucian", "enemyRobot", "enemyRobotRanged", "goal", "stageBuilding", "stageDoor", "enemyRobotFlying", "checkpoint", "enemyRobotBoss",
        "lucianSword", "lucianDrone"};

    std::array<OutlineSettings*, kOutlineTypeKeys.size()> OutlineEntries(ObjectOutlineSettings& settings)
    {
        return {&settings.Get(SceneObjectType::StageGround), &settings.Get(SceneObjectType::StagePlatform),
            &settings.Get(SceneObjectType::StageRamp), &settings.Get(SceneObjectType::StageCylinder),
            &settings.Get(SceneObjectType::Lucian), &settings.Get(SceneObjectType::EnemyRobot),
            &settings.Get(SceneObjectType::EnemyRobotRanged), &settings.Get(SceneObjectType::Goal),
            &settings.Get(SceneObjectType::StageBuilding), &settings.Get(SceneObjectType::StageDoor),
            &settings.Get(SceneObjectType::EnemyRobotFlying), &settings.Get(SceneObjectType::Checkpoint),
            &settings.Get(SceneObjectType::EnemyRobotBoss), &settings.LucianSword, &settings.LucianDrone};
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
        std::array<const char*, kOutlineTypeKeys.size() + 1> keys{};
        keys[0] = "defaults";
        for (std::size_t i = 0; i < kOutlineTypeKeys.size(); ++i)
        {
            keys[i + 1] = kOutlineTypeKeys[i];
        }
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
}
#endif
