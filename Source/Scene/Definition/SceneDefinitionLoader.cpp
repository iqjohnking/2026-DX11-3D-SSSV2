#include "Scene/Definition/SceneDefinitionLoader.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

#include "Camera/CameraInteractionSettingsLoader.h"
#include "Cutscene/CutsceneLoader.h"

#include "File/JsonFile.h"
#include "File/JsonData.h"

#include "File/AssetPath.h"

#include "Object/Terrain/StageBuilding.h"
#include "Scene/Definition/SceneDefinition.h"

using namespace DirectX::SimpleMath;

namespace
{
    using Json = nlohmann::json;

    // ----- 値の読み取り -----

    void Require(bool isCondition, const std::string& message)
    {
        if (!isCondition)
        {
            throw std::runtime_error(message);
        }
    }

    std::uint64_t ReadId(const Json& value)
    {
        Require(value.is_number_unsigned() && value.get<std::uint64_t>() != 0, "Expected a positive numeric ID: " + value.dump());
        return value.get<std::uint64_t>();
    }

    float Number(const Json& value)
    {
        Require(value.is_number(), "Expected a number.");
        const float number = value.get<float>();
        Require(std::isfinite(number), "Expected a finite number.");
        return number;
    }

    float Number(const Json& object, const char* key, float fallback)
    {
        if (object.contains(key))
        {
            return Number(object.at(key));
        }
        return fallback;
    }

    float Range(const Json& object, const char* key, float fallback, float minimum, float maximum)
    {
        const float number = Number(object, key, fallback);
        Require(number >= minimum && number <= maximum, std::string(key) + " is out of range.");
        return number;
    }

    Vector3 Vector(const Json& value)
    {
        Require(value.is_array() && value.size() == 3, "Expected three vector components.");
        return {Number(value[0]), Number(value[1]), Number(value[2])};
    }

    Vector3 Vector(const Json& object, const char* key, const Vector3& fallback)
    {
        if (object.contains(key))
        {
            return Vector(object.at(key));
        }
        return fallback;
    }

    std::string Indexed(const std::string& context, std::size_t index)
    {
        return context + "[" + std::to_string(index) + "]";
    }

    // ----- 関卡の見た目（Decode の順） -----

    Color ReadColor(const Json& object, const char* key, const Color& fallback)
    {
        if (!object.contains(key)) return fallback;

        const nlohmann::json& value = object.at(key);
        Require(value.is_array() && value.size() == 4, "Expected four linear color components.");
        Color color{Number(value[0]), Number(value[1]), Number(value[2]), Number(value[3])};
        Require(color.x >= 0.0f && color.y >= 0.0f && color.z >= 0.0f &&
            color.w >= 0.0f && color.w <= 1.0f, "Invalid linear color.");
        return color;
    }

    DistanceFogSettings ReadDistanceFog(const Json& value, const std::string& context)
    {
        JsonData::CheckKeys(value, {"start", "end", "strength"}, true, context);
        DistanceFogSettings fog;
        JsonData::Read(value, "start", fog.Start, context);
        JsonData::Read(value, "end", fog.End, context);
        JsonData::Read(value, "strength", fog.Strength, context);
        Require(std::isfinite(fog.Start) && std::isfinite(fog.End) && fog.Start >= 0.0f && fog.End > fog.Start,
            context + ".start and end must be ordered and non-negative.");
        Require(std::isfinite(fog.Strength) && fog.Strength >= 0.0f && fog.Strength <= 1.0f,
            context + ".strength must be within 0..1.");
        return fog;
    }

    StageWeather ReadWeather(const Json& object, const char* key, const std::string& context)
    {
        std::string name;
        JsonData::Read(object, key, name, context);
        for (const StageWeatherType& type : kStageWeatherTypes)
        {
            if (name == type.Key) return type.Type;
        }
        throw std::runtime_error(context + "." + key + ": unknown weather: " + name);
    }

    StageMinimapSettings ReadMinimap(const Json& parent, const char* key, const std::string& parentContext)
    {
        const std::string context = parentContext + "." + key;
        const Json& value = JsonData::Object(parent, key, parentContext);
        JsonData::CheckKeys(value, {"minFloorHeight", "maxFloorHeight", "sandWalkable"}, true, context);
        StageMinimapSettings minimap;
        JsonData::Read(value, "minFloorHeight", minimap.MinFloorHeight, context);
        JsonData::Read(value, "maxFloorHeight", minimap.MaxFloorHeight, context);
        JsonData::Read(value, "sandWalkable", minimap.IsSandWalkable, context);
        Require(minimap.MinFloorHeight < minimap.MaxFloorHeight, context + ".minFloorHeight must be smaller than maxFloorHeight.");
        return minimap;
    }

    Vector3 ReadFogColor(const Json& value, const std::string& context)
    {
        Vector3 color;
        JsonData::Read(value, "color", color, context);
        Require(color.x >= 0.0f && color.y >= 0.0f && color.z >= 0.0f &&
            color.x <= 1.0f && color.y <= 1.0f && color.z <= 1.0f, context + ".color must be three numbers within 0..1.");
        return color;
    }

    HeightFogSettings ReadHeightFog(const Json& value, const std::string& context)
    {
        JsonData::CheckKeys(value, {"color", "density", "heightFalloff", "startDistance", "maxOpacity", "skyDistance"}, true, context);
        HeightFogSettings heightFog;
        heightFog.Color = ReadFogColor(value, context);
        JsonData::ReadNonNegative(value, "density", heightFog.Density, context);
        JsonData::ReadNonNegative(value, "heightFalloff", heightFog.HeightFalloff, context);
        JsonData::ReadNonNegative(value, "startDistance", heightFog.StartDistance, context);
        JsonData::ReadNonNegative(value, "maxOpacity", heightFog.MaxOpacity, context);
        JsonData::ReadPositive(value, "skyDistance", heightFog.SkyDistance, context);
        Require(heightFog.MaxOpacity <= 1.0f, context + ".maxOpacity must be within 0..1.");
        return heightFog;
    }

    DustNoiseSettings ReadDustNoise(const Json& value, const std::string& context)
    {
        JsonData::CheckKeys(value, {"color", "strength", "startDistance", "scale", "stretch"}, true, context);
        DustNoiseSettings noise;
        noise.Color = ReadFogColor(value, context);
        JsonData::ReadNonNegative(value, "strength", noise.Strength, context);
        JsonData::ReadNonNegative(value, "startDistance", noise.StartDistance, context);
        JsonData::ReadPositive(value, "scale", noise.Scale, context);
        JsonData::ReadPositive(value, "stretch", noise.Stretch, context);
        Require(noise.Strength <= 1.0f, context + ".strength must be within 0..1.");
        return noise;
    }

    FogSettings ReadFog(const Json& object, const std::string& context, const AreaEnvironmentSettings& profile)
    {
        FogSettings fog;
        if (!object.contains("fog")) return fog;

        const Json& value = JsonData::Object(object, "fog", context);
        const std::string path = context + ".fog";
        JsonData::CheckKeys(value, {"distance", "heightFog", "dustNoise"}, false, path);
        if (value.contains("distance"))
        {
            Require(profile.BackgroundColor.has_value(), path + ".distance requires backgroundColor.");
            fog.Distance = ReadDistanceFog(JsonData::Object(value, "distance", path), path + ".distance");
        }
        if (value.contains("heightFog"))
        {
            fog.HeightFog = ReadHeightFog(JsonData::Object(value, "heightFog", path), path + ".heightFog");
        }
        if (value.contains("dustNoise"))
        {
            fog.DustNoise = ReadDustNoise(JsonData::Object(value, "dustNoise", path), path + ".dustNoise");
        }
        return fog;
    }

    Vector3 ReadNightColor(const Json& value, const char* key, const std::string& path)
    {
        Vector3 color;
        JsonData::Read(value, key, color, path);
        Require(!JsonData::HasNegativeComponent(color), path + "." + key + " must be non-negative.");
        return color;
    }

    MoonlightSettings ReadMoonlight(const Json& profile, const std::string& context)
    {
        const std::string path = context + ".moonlight";
        const Json& value = JsonData::Object(profile, "moonlight", context);
        JsonData::CheckKeys(value, {"moonYawDegrees", "moonPitchDegrees", "moonIntensity", "moonColor", "nightShadow", "nightAmbient"}, true, path);
        MoonlightSettings moon;
        JsonData::Read(value, "moonYawDegrees", moon.MoonYawDegrees, path);
        JsonData::ReadNonNegative(value, "moonPitchDegrees", moon.MoonPitchDegrees, path);
        JsonData::ReadNonNegative(value, "moonIntensity", moon.MoonIntensity, path);
        Require(moon.MoonPitchDegrees <= 90.0f, path + ".moonPitchDegrees must be within 0..90.");
        Require(std::abs(moon.MoonYawDegrees) <= 180.0f, path + ".moonYawDegrees must be within -180..180.");
        moon.MoonColor = ReadNightColor(value, "moonColor", path);
        moon.NightShadow = ReadNightColor(value, "nightShadow", path);
        moon.NightAmbient = ReadNightColor(value, "nightAmbient", path);
        return moon;
    }

    void ReadEnvironment(const Json& document, SceneDefinition& result)
    {
        const Json& cycle = JsonData::Object(document, "dayNight", "Level");
        JsonData::CheckKeys(cycle, {"startDegrees", "nightDegrees"}, true, "dayNight");
        JsonData::ReadNonNegative(cycle, "startDegrees", result.DayNight.StartDegrees, "dayNight");
        JsonData::ReadNonNegative(cycle, "nightDegrees", result.DayNight.NightDegrees, "dayNight");
        // 旧ステージで日夜変化が無効な場合だけ両方 0 を許す。
        const bool isDisabled = result.DayNight.StartDegrees == 0.0f && result.DayNight.NightDegrees == 0.0f;
        Require(isDisabled || (result.DayNight.StartDegrees <= 90.0f && result.DayNight.NightDegrees < result.DayNight.StartDegrees),
            "dayNight requires nightDegrees < startDegrees <= 90.");
        const Json& source = JsonData::Object(document, "environment", "Level");
        JsonData::CheckKeys(source, {"defaultProfileId", "blendSeconds", "profiles"}, true, "environment");
        JsonData::Read(source, "defaultProfileId", result.DefaultEnvironmentProfileId, "environment");
        JsonData::ReadNonNegative(source, "blendSeconds", result.EnvironmentBlendSeconds, "environment");
        const Json& profiles = JsonData::Object(source, "profiles", "environment");
        for (const auto& [id, value] : profiles.items())
        {
            Require(!id.empty(), "Environment profile ID must not be empty.");
            const std::string path = "environment.profiles." + id;
            JsonData::CheckKeys(value, {"backgroundColor", "fog", "skybox", "distanceFog", "heightFog", "dustNoise",
                "nightSurfaceSaturation", "nightSky", "nightSkyBrightness", "nightFog", "nightHeightFog", "nightDust", "nightSandTint"}, false, path);
            for (const char* key : {"nightSurfaceSaturation", "nightSky", "nightSkyBrightness", "nightFog", "nightHeightFog", "nightDust", "nightSandTint"})
            {
                Require(value.contains(key), path + "." + key + " is missing.");
            }
            AreaEnvironmentSettings profile;
            if (value.contains("backgroundColor"))
            {
                profile.BackgroundColor = ReadColor(value, "backgroundColor", Color{});
            }
            profile.Fog = ReadFog(value, path, profile);
            JsonData::Read(value, "skybox", profile.IsSkyboxEnabled, path);
            JsonData::Read(value, "distanceFog", profile.IsDistanceFogEnabled, path);
            JsonData::Read(value, "heightFog", profile.IsHeightFogEnabled, path);
            JsonData::Read(value, "dustNoise", profile.IsDustNoiseEnabled, path);
            JsonData::ReadNonNegative(value, "nightSurfaceSaturation", profile.NightSurfaceSaturation, path);
            Require(profile.NightSurfaceSaturation <= 1.0f, path + ".nightSurfaceSaturation must be within 0..1.");
            JsonData::ReadNonNegative(value, "nightSkyBrightness", profile.NightSkyBrightness, path);
            profile.NightSky = ReadNightColor(value, "nightSky", path);
            profile.NightFog = ReadNightColor(value, "nightFog", path);
            profile.NightHeightFog = ReadNightColor(value, "nightHeightFog", path);
            profile.NightDust = ReadNightColor(value, "nightDust", path);
            profile.NightSandTint = ReadNightColor(value, "nightSandTint", path);
            result.EnvironmentProfiles.emplace(id, std::move(profile));
        }
        Require(result.EnvironmentProfiles.contains(result.DefaultEnvironmentProfileId), "Unknown environment.defaultProfileId.");
    }

    // ----- 配置オブジェクト -----

    AtlasCellRect ReadAtlasRect(const Json& atlas, const char* key, const std::string& context)
    {
        const std::string path = context + "." + key;
        Require(atlas.contains(key) && atlas.at(key).is_array() && atlas.at(key).size() == 4,
            path + " must contain [left, top, right, bottom].");
        const Json& cells = atlas.at(key);
        for (const Json& cell : cells)
        {
            Require(cell.is_number_integer() && cell >= 0 && cell < PlatformAtlasSettings::kGridSize,
                path + " contains an invalid cell index.");
        }
        AtlasCellRect rect{cells[0].get<int>(), cells[1].get<int>(), cells[2].get<int>(), cells[3].get<int>()};
        Require(rect.Left <= rect.Right && rect.Top <= rect.Bottom, path + " has reversed bounds.");
        return rect;
    }

    StageDoorDefinition ReadDoor(const Json& value, const std::string& context)
    {
        // startsOpen は開いた状態で始まる扉だけに書く。
        JsonData::CheckKeys(value, {"openSeconds", "dropDistance", "shakeDistance", "shakeFrequency",
            "smokeEffect", "smokePositions", "startsOpen"}, false, context);
        for (const char* key : {"openSeconds", "dropDistance", "shakeDistance", "shakeFrequency", "smokeEffect", "smokePositions"})
        {
            Require(value.contains(key), context + "." + key + " is required.");
        }
        StageDoorDefinition door;
        JsonData::Read(value, "startsOpen", door.StartsOpen, context);
        JsonData::ReadPositive(value, "openSeconds", door.OpenSeconds, context);
        JsonData::ReadPositive(value, "dropDistance", door.DropDistance, context);
        JsonData::ReadNonNegative(value, "shakeDistance", door.ShakeDistance, context);
        JsonData::ReadNonNegative(value, "shakeFrequency", door.ShakeFrequency, context);
        JsonData::Read(value, "smokeEffect", door.SmokeEffect, context);
        const Json& positions = value.at("smokePositions");
        Require(positions.is_array(), context + ".smokePositions must be an array.");
        for (const Json& position : positions)
        {
            door.SmokePositions.push_back(Vector(position));
        }
        Require(door.SmokeEffect.empty() || !door.SmokePositions.empty(),
            context + ".smokePositions requires at least one position when smoke is enabled.");
        return door;
    }

    SceneObjectDefinition ReadObject(const Json& value)
    {
        Require(value.is_object(), "Object definition must be an object.");
        SceneObjectDefinition result;
        result.Id = std::to_string(ReadId(value.at("id")));
#if defined(_DEBUG)
        result.Name = value.at("name").get<std::string>();
        if (value.contains("folderId"))
        {
            result.FolderId = ReadId(value.at("folderId"));
        }
#endif
        if (value.contains("parentId"))
        {
            result.ParentId = std::to_string(ReadId(value.at("parentId")));
        }
        const std::string type = value.at("type").get<std::string>();
        if (type == "StageGround")
        {
            result.Type = SceneObjectType::StageGround;
        }
        else if (type == "StageDoor")
        {
            result.Type = SceneObjectType::StageDoor;
        }
        else if (type == "StagePlatform")
        {
            result.Type = SceneObjectType::StagePlatform;
        }
        else if (type == "StageRamp")
        {
            result.Type = SceneObjectType::StageRamp;
        }
        else if (type == "StageCylinder")
        {
            result.Type = SceneObjectType::StageCylinder;
        }
        else if (type == "StageBuilding")
        {
            result.Type = SceneObjectType::StageBuilding;
        }
        else if (type == "Lucian")
        {
            result.Type = SceneObjectType::Lucian;
        }
        else if (type == "EnemyRobot")
        {
            result.Type = SceneObjectType::EnemyRobot;
        }
        else if (type == "EnemyRobotRanged")
        {
            result.Type = SceneObjectType::EnemyRobotRanged;
        }
        else if (type == "EnemyRobotFlying")
        {
            result.Type = SceneObjectType::EnemyRobotFlying;
        }
        else if (type == "EnemyRobotBoss")
        {
            result.Type = SceneObjectType::EnemyRobotBoss;
        }
        else if (type == "Goal")
        {
            result.Type = SceneObjectType::Goal;
        }
        else if (type == "Checkpoint")
        {
            result.Type = SceneObjectType::Checkpoint;
        }
        else
        {
            throw std::runtime_error("Unsupported V2 object type: " + type);
        }
        result.IsActive = value.value("active", true);
        const std::string objectContext = "Object " + result.Id;
        if (value.contains("summoned"))
        {
            Require(IsEnemyType(result.Type), objectContext + ".summoned requires an enemy.");
            JsonData::Read(value, "summoned", result.IsSummoned, objectContext);
        }
        if (value.contains("collisionEnabled"))
        {
            Require(IsTerrainType(result.Type), objectContext + ".collisionEnabled requires a terrain object.");
            JsonData::Read(value, "collisionEnabled", result.IsCollisionEnabled, objectContext);
        }
        Require(!value.contains("cameraObstacle"), "Object " + result.Id + ".cameraObstacle is not supported in format 3.");
        const std::string cameraContext = "Object " + result.Id + ".cameraInteraction";
        CameraInteractionSettings& interaction = result.CameraInteraction;
        CameraInteractionSettingsLoader::Read(
            JsonData::Object(value, "cameraInteraction", "Object " + result.Id), interaction, cameraContext);
        if (!AllowsCameraQueries(result.Type) && (interaction.IsCollisionEnabled || interaction.IsOcclusionFadeEnabled))
        {
            JsonData::Fail(cameraContext, "this object type does not participate in camera collision or occlusion.");
        }
        const nlohmann::json& transform = value.value("transform", Json::object());
        Require(transform.is_object(), "Transform must be an object.");
        result.InitialTransform.SetPosition(Vector(transform, "position", Vector3::Zero));
        const Vector3 degrees = Vector(transform, "rotationDegrees", Vector3::Zero);
        result.InitialTransform.SetRotation(degrees * (DirectX::XM_PI / 180.0f));
        const Vector3 scale = Vector(transform, "scale", Vector3::One);
        Require(scale.x > 0.0f && scale.y > 0.0f && scale.z > 0.0f, "Object scale must be positive.");
        result.InitialTransform.SetScale(scale);
        if (result.Type == SceneObjectType::StageCylinder)
        {
            Require(std::abs(scale.x - scale.z) < 1.0e-6f, "Cylinder requires equal X/Z scale.");
        }
        const nlohmann::json& properties = value.value("properties", Json::object());
        Require(properties.is_object(), "Object properties must be an object.");
        if (result.Type == SceneObjectType::StageBuilding)
        {
            Require(properties.contains("buildingIndex") && properties.at("buildingIndex").is_number_integer(),
                "StageBuilding requires an integer buildingIndex.");
            result.BuildingIndex = properties.at("buildingIndex").get<int>();
            Require(result.BuildingIndex >= 1 && result.BuildingIndex <= StageBuilding::kModelCount,
                "buildingIndex must be 1 to " + std::to_string(StageBuilding::kModelCount) + ".");
        }
        if (properties.contains("collisionOnly"))
        {
            const std::string context = "Object " + result.Id + ".properties.collisionOnly";
            Require(result.Type == SceneObjectType::StagePlatform, context + " requires StagePlatform.");
            const Json& collisionOnly = properties.at("collisionOnly");
            Require(collisionOnly.is_boolean(), context + " must be a boolean.");
            result.IsCollisionOnly = collisionOnly.get<bool>();
        }
        if (result.Type == SceneObjectType::StageDoor)
        {
            const std::string context = "Object " + result.Id + ".properties";
            result.Door = ReadDoor(JsonData::Object(properties, "door", context), context + ".door");
        }
        else
        {
            Require(!properties.contains("door"), "Object " + result.Id + ".properties.door requires StageDoor.");
        }
        if (properties.contains("platformAtlas"))
        {
            const std::string context = "Object " + result.Id + ".properties.platformAtlas";
            Require(result.Type == SceneObjectType::StagePlatform || result.Type == SceneObjectType::StageDoor ||
                result.Type == SceneObjectType::StageRamp || result.Type == SceneObjectType::StageCylinder,
                context + " requires StagePlatform, StageDoor, StageRamp, or StageCylinder.");
            const Json& atlas = JsonData::Object(properties, "platformAtlas", "Object " + result.Id + ".properties");
            JsonData::CheckKeys(atlas, {"top", "sides", "unitsPerCell"}, false, context);
            PlatformAtlasSettings settings{ReadAtlasRect(atlas, "top", context), ReadAtlasRect(atlas, "sides", context)};
            if (atlas.contains("unitsPerCell"))
            {
                const Json& units = atlas.at("unitsPerCell");
                Require(units.is_number(), context + ".unitsPerCell must be a number.");
                const float unitsPerCell = units.get<float>();
                Require(std::isfinite(unitsPerCell) && unitsPerCell >= 0.01f && unitsPerCell <= 10000.0f,
                    context + ".unitsPerCell must be between 0.01 and 10000.");
                settings.UnitsPerCell = unitsPerCell;
            }
            result.PlatformAtlas = settings;
        }
        if (properties.contains("heightmap"))
        {
            Require(result.Type == SceneObjectType::StageGround, "Object " + result.Id + ".properties.heightmap is only for StageGround.");
            Require(properties.at("heightmap").is_string() && !properties.at("heightmap").get<std::string>().empty(),
                "Object " + result.Id + ".properties.heightmap must be a non-empty path.");
            result.Heightmap = properties.at("heightmap").get<std::string>();
        }
        // 地面は高度図の有無で回せる軸が変わるため、heightmap を読んだ後で確かめる。
        if (!AllowsFullRotation(result.Type, !result.Heightmap.empty()))
        {
            Require(std::abs(degrees.x) < 1.0e-6f && std::abs(degrees.z) < 1.0e-6f,
                "Object " + result.Id + ": this object type supports yaw rotation only.");
        }
        if (properties.contains("diffuseTexture"))
        {
            Require(result.Type == SceneObjectType::StageGround, "Object " + result.Id + ".properties.diffuseTexture is only for StageGround.");
            const Json& diffuseTexture = properties.at("diffuseTexture");
            Require(diffuseTexture.is_string() && !diffuseTexture.get_ref<const std::string&>().empty(),
                "Object " + result.Id + ".properties.diffuseTexture must be a non-empty path.");
            result.DiffuseTexture = diffuseTexture.get<std::string>();
        }
        if (properties.contains("terrainBlend"))
        {
            const std::string context = "Object " + result.Id + ".properties.terrainBlend";
            Require(result.Type == SceneObjectType::StageGround && !result.DiffuseTexture.empty(),
                context + " requires StageGround with diffuseTexture.");
            const Json& blend = properties.at("terrainBlend");
            Require(blend.is_object(), context + " must be an object.");
            JsonData::CheckKeys(blend, {"texture", "maskScale", "maskLow", "maskHigh",
                "distanceStart", "distanceEnd", "farUvScale", "opacity",
                "slopeShadeLow", "slopeShadeHigh", "slopeShadeStrength", "slopeShadeTint", "colorVariation"}, false, context);
            for (const char* key : {"texture", "maskScale", "maskLow", "maskHigh",
                "distanceStart", "distanceEnd", "farUvScale"})
            {
                Require(blend.contains(key), context + "." + key + " is missing.");
            }
            TerrainBlendSettings settings;
            JsonData::Read(blend, "texture", settings.Texture, context);
            JsonData::Read(blend, "maskScale", settings.MaskScale, context);
            JsonData::Read(blend, "maskLow", settings.MaskLow, context);
            JsonData::Read(blend, "maskHigh", settings.MaskHigh, context);
            JsonData::Read(blend, "opacity", settings.Opacity, context);
            JsonData::Read(blend, "distanceStart", settings.DistanceStart, context);
            JsonData::Read(blend, "distanceEnd", settings.DistanceEnd, context);
            JsonData::Read(blend, "farUvScale", settings.FarUvScale, context);
            JsonData::Read(blend, "slopeShadeLow", settings.SlopeShadeLow, context);
            JsonData::Read(blend, "slopeShadeHigh", settings.SlopeShadeHigh, context);
            JsonData::Read(blend, "slopeShadeStrength", settings.SlopeShadeStrength, context);
            Require(!settings.Texture.empty(), context + ".texture must be a non-empty path.");
            Require(std::isfinite(settings.MaskScale) && settings.MaskScale > 0.0f, context + ".maskScale must be positive.");
            Require(std::isfinite(settings.MaskLow) && std::isfinite(settings.MaskHigh) &&
                settings.MaskLow >= 0.0f && settings.MaskHigh <= 1.0f && settings.MaskLow < settings.MaskHigh,
                context + ".maskLow and maskHigh must be ordered within 0..1.");
            Require(std::isfinite(settings.Opacity) && settings.Opacity >= 0.0f && settings.Opacity <= 1.0f,
                context + ".opacity must be within 0..1.");
            Require(std::isfinite(settings.DistanceStart) && std::isfinite(settings.DistanceEnd) &&
                settings.DistanceStart >= 0.0f && settings.DistanceEnd > settings.DistanceStart,
                context + ".distanceStart and distanceEnd must be ordered and non-negative.");
            Require(std::isfinite(settings.FarUvScale) && settings.FarUvScale > 0.0f,
                context + ".farUvScale must be positive.");
            Require(settings.SlopeShadeLow >= 0.0f && settings.SlopeShadeHigh <= 1.0f &&
                settings.SlopeShadeLow < settings.SlopeShadeHigh, context + ".slopeShadeLow and slopeShadeHigh must be ordered within 0..1.");
            Require(settings.SlopeShadeStrength >= 0.0f && settings.SlopeShadeStrength <= 1.0f,
                context + ".slopeShadeStrength must be within 0..1.");
            // 色の倍率は 0〜2。地面の色を大きく変えすぎないための範囲。
            const auto isTint = [](const DirectX::SimpleMath::Vector3& tint)
            {
                return std::isfinite(tint.x) && std::isfinite(tint.y) && std::isfinite(tint.z) &&
                    tint.x >= 0.0f && tint.y >= 0.0f && tint.z >= 0.0f && tint.x <= 2.0f && tint.y <= 2.0f && tint.z <= 2.0f;
            };
            JsonData::Read(blend, "slopeShadeTint", settings.SlopeShadeTint, context);
            Require(isTint(settings.SlopeShadeTint), context + ".slopeShadeTint must be three numbers within 0..2.");
            if (blend.contains("colorVariation"))
            {
                const std::string variationContext = context + ".colorVariation";
                const Json& variation = JsonData::Object(blend, "colorVariation", context);
                JsonData::CheckKeys(variation, {"scale", "strength", "heightLow", "heightHigh", "lowTint", "highTint"}, true,
                    variationContext);
                JsonData::Read(variation, "scale", settings.VariationScale, variationContext);
                JsonData::Read(variation, "strength", settings.VariationStrength, variationContext);
                JsonData::Read(variation, "heightLow", settings.VariationHeightLow, variationContext);
                JsonData::Read(variation, "heightHigh", settings.VariationHeightHigh, variationContext);
                JsonData::Read(variation, "lowTint", settings.VariationLowTint, variationContext);
                JsonData::Read(variation, "highTint", settings.VariationHighTint, variationContext);
                Require(std::isfinite(settings.VariationScale) && settings.VariationScale > 0.0f,
                    variationContext + ".scale must be positive.");
                Require(std::isfinite(settings.VariationStrength) && settings.VariationStrength >= 0.0f && settings.VariationStrength <= 1.0f,
                    variationContext + ".strength must be within 0..1.");
                Require(std::isfinite(settings.VariationHeightLow) && std::isfinite(settings.VariationHeightHigh) &&
                    settings.VariationHeightLow < settings.VariationHeightHigh,
                    variationContext + ".heightLow must be less than heightHigh.");
                Require(isTint(settings.VariationLowTint), variationContext + ".lowTint must be three numbers within 0..2.");
                Require(isTint(settings.VariationHighTint), variationContext + ".highTint must be three numbers within 0..2.");
            }
            result.TerrainBlend = settings;
        }
        result.Size = Vector(properties, "size", result.Size);
        Require(result.Size.x >= 0.01f && result.Size.y >= 0.01f && result.Size.z >= 0.01f,
            "Object size must be at least 0.01, matching V2 terrain limits.");
        result.Radius = Range(properties, "radius", result.Radius, 0.01f, 10000.0f);
        result.BottomLength = Range(properties, "bottomLength", result.BottomLength, 0.01f, 10000.0f);
        result.TopLength = Range(properties, "topLength", result.TopLength, 0.01f, result.BottomLength);
        result.TopPosition = Range(properties, "topPosition", result.TopPosition, 0.0f, 1.0f);
        if (value.contains("appearance"))
        {
            const Json& appearance = value.at("appearance");
            Require(appearance.is_object(), "Object appearance must be an object.");
            SceneObjectAppearanceSettings settings;
            // 外輪郭は種類ごとの共通設定へ移した。古い配置の値を黙って捨てない。
            Require(!appearance.contains("outline"),
                "Object outline moved to assets/settings/rendering.json outline; remove appearance.outline.");
            settings.Tint = ReadColor(appearance, "tint", settings.Tint);
            result.Appearance = settings;
        }
        return result;
    }

    // ----- ロック・演出・扉 -----

    // ロック・演出・扉を読む。互いの ID と配置オブジェクトの ID を確かめる。
    // 旧版の「撃破で開くロック」と「演出から扉を開くロック」を直接の操作へ移す。
    Json MigrateStageLocks(const Json& source)
    {
        Require(!source.contains("mechanisms"), "Level cannot mix legacy locks and mechanisms.");
        Json document = source;
        const Json locks = source.value("locks", Json::array());
        const Json doors = source.value("doors", Json::array());
        Require(locks.is_array() && doors.is_array(), "Legacy Level.locks and Level.doors must be arrays.");

        std::map<std::string, Json> actions;
        std::set<std::string> ids;
        for (const Json& lock : locks)
        {
            const std::string id = lock.at("id").get<std::string>();
            Require(!id.empty() && ids.insert(id).second, "Legacy lock IDs must be unique and non-empty.");
            actions.emplace(id, Json::array());
        }

        for (const Json& door : doors)
        {
            const std::string id = door.at("objectId").get<std::string>();
            Json& objects = document.at("objects");
            const auto object = std::find_if(objects.begin(), objects.end(),
                [&id](const Json& entry) { return entry.at("id") == id; });
            Require(object != objects.end() && object->at("type") == "StagePlatform" && object->value("active", true) &&
                !object->at("properties").value("collisionOnly", false),
                "Legacy door requires a visible active StagePlatform: " + id);
            (*object)["type"] = "StageDoor";
            Json settings = door;
            settings.erase("id");
            settings.erase("objectId");
            settings.erase("lockId");
            (*object)["properties"]["door"] = std::move(settings);
            actions.at(door.at("lockId").get<std::string>()).push_back({{"type", "openDoor"}, {"targetId", id}});
        }

        // 旧版の演出は手順の形が違うため、cutscene_*.json の時間軸へ手で移す。
        Require(!document.contains("cutscenes"), "Legacy Level.cutscenes must be moved to cutscene_*.json files.");

        Json mechanisms = Json::array();
        for (const Json& lock : locks)
        {
            const Json& condition = lock.at("condition");
            if (condition.at("type") == "manual") continue;

            const std::string id = lock.at("id").get<std::string>();
            const Json& targets = actions.at(id);
            std::size_t suffix = 1;
            for (const Json& action : targets)
            {
                std::string ruleId = id;
                if (suffix > 1)
                {
                    do
                    {
                        ruleId = id + "_" + std::to_string(suffix++);
                    } while (!ids.insert(ruleId).second);
                }
                else
                {
                    ++suffix;
                }
                mechanisms.push_back({{"id", ruleId}, {"condition", condition}, {"action", action}});
            }
        }
        document.erase("locks");
        document.erase("doors");
        document["mechanisms"] = std::move(mechanisms);
        return document;
    }

    void RequireDoor(const SceneDefinition& definition, const std::string& id, const std::string& context)
    {
        const SceneObjectDefinition* object = definition.FindObject(id);
        Require(object && object->IsActive && object->Type == SceneObjectType::StageDoor,
            context + " must name an active StageDoor.");
    }

    // 召喚の対象は、召喚待ちの印が付いた有効な敵だけ。同じ敵を二度並べない。
    void ReadSummonIds(const SceneDefinition& definition, const std::vector<std::string>& value, std::vector<std::string>& outIds, const std::string& context)
    {
        Require(!value.empty(), context + " must be a non-empty array.");
        std::set<std::string> ids;
        for (const std::string& id : value)
        {
            const SceneObjectDefinition* object = definition.FindObject(id);
            Require(object && object->IsActive && object->IsSummoned && ids.insert(id).second,
                context + " must name distinct active enemies marked summoned: " + id);
            outIds.push_back(id);
        }
    }

    template <typename LoadCutscene>
    void ReadStageMechanisms(const Json& document, SceneDefinition& result, const LoadCutscene& loadCutscene)
    {
        Require(!document.contains("cutscenes"), "Level.cutscenes moved to cutscene_*.json files; reference them with playCutscene.");

        const Json mechanisms = document.value("mechanisms", Json::array());
        Require(mechanisms.is_array(), "Level.mechanisms must be an array.");
        std::set<std::string> ids;
        for (std::size_t index = 0; index < mechanisms.size(); ++index)
        {
            const std::string context = Indexed("Level.mechanisms", index);
            const Json& value = mechanisms[index];
            JsonData::CheckKeys(value, {"id", "condition", "action"}, true, context);
            StageMechanismDefinition rule;
            JsonData::Read(value, "id", rule.Id, context);
            Require(!rule.Id.empty() && ids.insert(rule.Id).second, context + ".id must be unique and non-empty.");
            const Json& condition = JsonData::Object(value, "condition", context);
            const std::string conditionContext = context + ".condition";
            std::string type;
            JsonData::Read(condition, "type", type, conditionContext);
            if (type == "defeatCount")
            {
                JsonData::CheckKeys(condition, {"type", "count"}, true, conditionContext);
                JsonData::Read(condition, "count", rule.EnemyCount, conditionContext);
                Require(rule.EnemyCount > 0, conditionContext + ".count must be positive.");
            }
            else if (type == "defeatEnemies")
            {
                JsonData::CheckKeys(condition, {"type", "enemyIds"}, true, conditionContext);
                rule.ConditionType = StageMechanismDefinition::Condition::DefeatEnemies;
                const Json& enemies = condition.at("enemyIds");
                Require(enemies.is_array() && !enemies.empty(), conditionContext + ".enemyIds must be a non-empty array.");
                std::set<std::string> enemyIds;
                for (const Json& enemy : enemies)
                {
                    const std::string id = std::to_string(ReadId(enemy));
                    const SceneObjectDefinition* object = result.FindObject(id);
                    Require(object && object->IsActive && IsEnemyType(object->Type) && enemyIds.insert(id).second,
                        conditionContext + ".enemyIds must name distinct active enemies: " + id);
                    rule.EnemyIds.push_back(id);
                }
            }
            else if (type == "reachCheckpoint")
            {
                JsonData::CheckKeys(condition, {"type", "checkpointId"}, true, conditionContext);
                rule.ConditionType = StageMechanismDefinition::Condition::ReachCheckpoint;
                rule.CheckpointId = std::to_string(ReadId(condition.at("checkpointId")));
                const SceneObjectDefinition* object = result.FindObject(rule.CheckpointId);
                Require(object && object->IsActive && object->Type == SceneObjectType::Checkpoint,
                    conditionContext + ".checkpointId must name an active Checkpoint.");
            }
            else
            {
                JsonData::Fail(conditionContext + ".type", "unknown mechanism condition.");
            }

            const Json& action = JsonData::Object(value, "action", context);
            const std::string actionContext = context + ".action";
            JsonData::Read(action, "type", type, actionContext);
            if (type == "summonEnemies")
            {
                JsonData::CheckKeys(action, {"type", "enemyIds"}, true, actionContext);
                rule.ActionType = StageMechanismDefinition::Action::SummonEnemies;
                const Json& enemies = action.at("enemyIds");
                Require(enemies.is_array(), actionContext + ".enemyIds must be an array.");
                std::vector<std::string> targets;
                for (const Json& enemy : enemies)
                {
                    targets.push_back(std::to_string(ReadId(enemy)));
                }
                ReadSummonIds(result, targets, rule.SummonIds, actionContext + ".enemyIds");
                result.Mechanisms.push_back(std::move(rule));
                continue;
            }
            if (type == "openDoor")
            {
                JsonData::CheckKeys(action, {"type", "targetId"}, true, actionContext);
                rule.TargetId = std::to_string(ReadId(action.at("targetId")));
                RequireDoor(result, rule.TargetId, actionContext + ".targetId");
            }
            else if (type == "playCutscene" || type == "victory")
            {
                JsonData::CheckKeys(action, {"type", "targetId"}, true, actionContext);
                JsonData::Read(action, "targetId", rule.TargetId, actionContext);
                const bool isVictory = type == "victory";
                rule.ActionType = isVictory ? StageMechanismDefinition::Action::Victory : StageMechanismDefinition::Action::PlayCutscene;
                CutsceneDefinition cutscene;
                std::string error;
                if (!loadCutscene(result, rule.TargetId, cutscene, error) ||
                    !CutsceneLoader::Prepare(cutscene, result, isVictory, error))
                {
                    JsonData::Fail(actionContext, error);
                }
                result.PreparedCutscenes.insert_or_assign(rule.TargetId, std::move(cutscene));
            }
            else
            {
                JsonData::Fail(actionContext + ".type", "unknown mechanism action.");
            }
            result.Mechanisms.push_back(std::move(rule));
        }
    }

    // ----- Camera／Lighting profile -----

    AreaCameraSettings ReadCamera(const Json& value)
    {
        Require(value.is_object(), "Camera settings must be an object.");
        AreaCameraSettings result;
        const std::string mode = value.value("mode", "Orbit");
        if (mode == "Orbit")
        {
            result.Mode = AreaCameraMode::Orbit;
        }
        else if (mode == "FixedAngle")
        {
            result.Mode = AreaCameraMode::FixedAngle;
        }
        else
        {
            throw std::runtime_error("Unknown camera mode: " + mode);
        }
        const std::string input = value.value("inputMode", "Orbit");
        if (input == "Orbit")
        {
            result.InputMode = AreaCameraInputMode::Orbit;
        }
        else if (input == "LookAhead")
        {
            result.InputMode = AreaCameraInputMode::LookAhead;
        }
        else if (input == "None")
        {
            result.InputMode = AreaCameraInputMode::None;
        }
        else
        {
            throw std::runtime_error("Unknown camera input mode: " + input);
        }
        Require(result.Mode != AreaCameraMode::FixedAngle || result.InputMode != AreaCameraInputMode::Orbit,
            "FixedAngle camera requires LookAhead or None input.");
        result.FieldOfViewDegrees = Range(value, "fieldOfViewDegrees", result.FieldOfViewDegrees, 1.0f, 179.0f);
        result.YawDegrees = Number(value, "yawDegrees", result.YawDegrees);
        if (value.contains("positionYaw"))
        {
            constexpr const char* kContext = "camera.positionYaw";
            Require(result.Mode == AreaCameraMode::FixedAngle, "camera.positionYaw requires FixedAngle.");
            const Json& yaw = JsonData::Object(value, "positionYaw", "camera");
            JsonData::CheckKeys(yaw, {"start", "end", "endYawDegrees"}, true, kContext);
            const Vector3 start = Vector(yaw.at("start"));
            const Vector3 end = Vector(yaw.at("end"));
            const float lengthSquared = Vector3(end.x - start.x, 0.0f, end.z - start.z).LengthSquared();
            Require(std::isfinite(lengthSquared) && lengthSquared > 1.0e-6f,
                "camera.positionYaw requires distinct start and end positions in XZ.");
            result.PositionYaw = CameraPositionYawSettings{start, end, Number(yaw.at("endYawDegrees"))};
        }
        result.PitchDegrees = Range(value, "pitchDegrees", result.PitchDegrees, -88.0f, 88.0f);
        result.AngleSmoothSpeed = Range(value, "angleSmoothSpeed", result.AngleSmoothSpeed, 0.0f, 1000.0f);
        result.FieldOfViewSmoothSpeed = Range(value, "fieldOfViewSmoothSpeed", result.FieldOfViewSmoothSpeed, 0.0f, 1000.0f);
        GameplayCameraControllerSettings& controller = result.Controller;
        controller.YawSpeedDegrees = Range(value, "yawSpeedDegrees", controller.YawSpeedDegrees, 0.0f, 1000.0f);
        controller.PitchSpeedDegrees = Range(value, "pitchSpeedDegrees", controller.PitchSpeedDegrees, 0.0f, 1000.0f);
        controller.MouseRadiansPerPixel = Range(value, "mouseRadiansPerPixel", controller.MouseRadiansPerPixel, 0.0f, 1.0f);
        controller.MouseTurnEaseInSeconds = Range(value, "mouseTurnEaseInSeconds", controller.MouseTurnEaseInSeconds, 0.0f, 1.0f);
        controller.MinPitchDegrees = Range(value, "minPitchDegrees", controller.MinPitchDegrees, -88.0f, 88.0f);
        controller.MaxPitchDegrees = Range(value, "maxPitchDegrees", controller.MaxPitchDegrees, -88.0f, 88.0f);
        Require(controller.MinPitchDegrees <= controller.MaxPitchDegrees, "Invalid camera pitch limits.");
        controller.InitialPitchDegrees = Range(value, "initialPitchDegrees", controller.InitialPitchDegrees,
            controller.MinPitchDegrees, controller.MaxPitchDegrees);
        controller.ResetSeconds = Range(value, "resetSeconds", controller.ResetSeconds, 0.0f, 10.0f);
        controller.IsXInverted = value.value("invertX", false);
        controller.IsYInverted = value.value("invertY", false);
        controller.LookAtOffset = Vector(value, "lookAtOffset", controller.LookAtOffset);
        controller.ViewPitchOffsetDegrees = Range(value, "viewPitchOffsetDegrees", controller.ViewPitchOffsetDegrees, -45.0f, 45.0f);
        const nlohmann::json& arm = value.value("arm", Json::object());
        Require(arm.is_object(), "Camera arm must be an object.");
        result.Arm.ArmLength = Range(arm, "length", result.Arm.ArmLength, 0.01f, 10000.0f);
        result.Arm.TargetOffset = Vector(arm, "targetOffset", result.Arm.TargetOffset);
        result.Arm.SocketOffset = Vector(arm, "socketOffset", result.Arm.SocketOffset);
        result.Arm.PositionLagSpeed = Range(arm, "positionLagSpeed", result.Arm.PositionLagSpeed, 0.0f, 1000.0f);
        result.Arm.DeadZoneRadius = Range(arm, "deadZoneRadius", result.Arm.DeadZoneRadius, 0.0f, 10000.0f);
        result.Arm.FocusCentering = Range(arm, "focusCentering", result.Arm.FocusCentering, 0.0f, 1.0f);
        result.Arm.IsCollisionEnabled = arm.value("collisionEnabled", result.Arm.IsCollisionEnabled);
        result.Arm.CollisionMargin = Range(arm, "collisionMargin", result.Arm.CollisionMargin, 0.0f, 1000.0f);
        result.Arm.RecoverSpeed = Range(arm, "recoverSpeed", result.Arm.RecoverSpeed, 0.0f, 1000.0f);
        const std::string space = value.value("lookAheadSpace", "CameraLocal");
        if (space == "CameraLocal")
        {
            result.LookAheadSpace = AreaLookAheadSpace::CameraLocal;
        }
        else if (space == "WorldXZ")
        {
            result.LookAheadSpace = AreaLookAheadSpace::WorldXZ;
        }
        else
        {
            throw std::runtime_error("Unknown look-ahead space: " + space);
        }
        if (value.contains("lookAheadMaxOffset"))
        {
            const nlohmann::json& offset = value.at("lookAheadMaxOffset");
            Require(offset.is_array() && offset.size() == 2, "Expected two look-ahead components.");
            result.LookAheadMaxOffset = {Number(offset[0]), Number(offset[1])};
            Require(result.LookAheadMaxOffset.x >= 0.0f && result.LookAheadMaxOffset.y >= 0.0f,
                "Look-ahead offsets must not be negative.");
        }
        result.LookAheadSmoothSpeed = Range(value, "lookAheadSmoothSpeed", result.LookAheadSmoothSpeed, 0.0f, 1000.0f);
        return result;
    }

    ToonAreaSettings ReadToonArea(const Json& value, ToonAreaSettings settings, float maxSmoothness)
    {
        Require(value.is_object(), "Toon area must be an object.");
        settings.ShadowColor = ReadColor(value, "shadowColor", settings.ShadowColor);
        settings.ShadowThreshold = Range(value, "shadowThreshold", settings.ShadowThreshold, 0.0f, 1.0f);
        settings.ShadowSmoothness = Range(value, "shadowSmoothness", settings.ShadowSmoothness, 0.0f, maxSmoothness);
        settings.MinLight = Range(value, "minLight", settings.MinLight, 0.0f, 1.0f);
        return settings;
    }

    AreaLightingSettings ReadLighting(const Json& value)
    {
        Require(value.is_object(), "Lighting settings must be an object.");
        AreaLightingSettings result;
        const nlohmann::json& directional = value.value("directional", Json::object());
        Require(directional.is_object(), "Directional light must be an object.");
        result.Directional.Ambient = ReadColor(directional, "ambient", result.Directional.Ambient);
        result.Directional.Diffuse = ReadColor(directional, "diffuse", result.Directional.Diffuse);
        if (directional.contains("direction"))
        {
            Vector3 direction = Vector(directional.at("direction"));
            const double length = std::hypot(static_cast<double>(direction.x),
                static_cast<double>(direction.y), static_cast<double>(direction.z));
            Require(length > 1.0e-6 && std::isfinite(length), "Light direction must not be zero.");
            result.Directional.Direction = {static_cast<float>(direction.x / length),
                static_cast<float>(direction.y / length), static_cast<float>(direction.z / length), 0.0f};
        }
        const nlohmann::json& toon = value.value("toon", Json::object());
        Require(toon.is_object(), "Toon settings must be an object.");
        result.Toon.BodyToon = ReadToonArea(toon.value("body", Json::object()), result.Toon.BodyToon, 0.5f);
        result.Toon.FaceToon = ReadToonArea(toon.value("face", Json::object()), result.Toon.FaceToon, 0.001f);
        return result;
    }

    // ----- 移動方式 -----

    Vector3 Axis(const Json& object, const char* key, const Vector3& fallback)
    {
        Vector3 axis = Vector(object, key, fallback);
        const double length = std::hypot(static_cast<double>(axis.x), static_cast<double>(axis.z));
        Require(std::abs(axis.y) <= 1.0e-6f && length > 1.0e-6 && std::isfinite(length),
            std::string(key) + " must be a nonzero horizontal axis.");
        axis = {static_cast<float>(axis.x / length), 0.0f, static_cast<float>(axis.z / length)};
        return axis;
    }

    AreaMovementSettings ReadMovement(const Json& value)
    {
        Require(value.is_object(), "Movement settings must be an object.");
        AreaMovementSettings result;
        const std::string mode = value.value("mode", "Free3D");
        if (mode == "Free3D")
        {
            result.Mode = AreaMovementMode::Free3D;
        }
        else if (mode == "SideAxis")
        {
            result.Mode = AreaMovementMode::SideAxis;
        }
        else if (mode == "TopDown2D")
        {
            result.Mode = AreaMovementMode::TopDown2D;
        }
        else if (mode == "Rail")
        {
            result.Mode = AreaMovementMode::Rail;
        }
        else
        {
            throw std::runtime_error("Unknown movement mode: " + mode);
        }
        result.MoveAxis = Axis(value, "moveAxis", result.MoveAxis);
        result.IsSideAxisHorizontalInputEnabled = value.value("enableSideAxisHorizontalInput", false);
        result.RailAxis = Axis(value, "railAxis", result.RailAxis);
        result.RailPoint = Vector(value, "railPoint", result.RailPoint);
        result.IsRailAlignmentEnabled = value.value("enableRailAlign", false);
        result.RailAlignSpeed = Range(value, "railAlignSpeed", result.RailAlignSpeed, 0.0f, 1000.0f);
        result.DirectionHoldSeconds = Range(value, "directionHoldSeconds", result.DirectionHoldSeconds, 0.0f, 60.0f);
        result.DirectionHoldBreakAngleDegrees = Range(value, "directionHoldBreakAngleDegrees",
            result.DirectionHoldBreakAngleDegrees, 0.0f, 180.0f);
        return result;
    }
}

// ===== 読み込み =====

#if defined(_DEBUG)
std::vector<std::string> SceneDefinitionLoader::ListStages(std::string& error)
{
    std::string resolved;
    if (!AssetPath::Resolve("assets/stage", resolved, error)) return {};
    const std::filesystem::path root(std::u8string(resolved.begin(), resolved.end()));
    std::vector<std::string> paths;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        if (path.parent_path() == root) continue;
        if (!it->is_regular_file(ec) || path.extension() != ".json" || path.filename().native().starts_with(L"cutscene_")) continue;
        const auto relative = path.lexically_relative(root).generic_u8string();
        paths.push_back("assets/stage/" + std::string(relative.begin(), relative.end()));
    }
    if (ec)
    {
        error = ec.message();
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}
#endif

// 物件と演出をどこから取り出すかだけを呼び出し側に任せ、残りの検証は共通にする。
template <typename GetObjects, typename LoadCutscene>
static bool DecodeStage(const Json& source, const std::string& stagePath, SceneDefinition& outDefinition, std::string& error,
    const GetObjects& getObjects, const LoadCutscene& loadCutscene)
{
    try
    {
        Require(source.is_object(), "Level must be an object.");
        JsonData::RequireFormatVersion(source, 3, "Level");
        const bool isLegacy = source.contains("locks") || source.contains("doors");
        const Json migrated = isLegacy ? MigrateStageLocks(source) : Json{};
        const Json& document = isLegacy ? migrated : source;
        SceneDefinition result;
        result.StagePath = stagePath;
        result.Name = document.at("name").get<std::string>();
        result.PlayerId = std::to_string(ReadId(document.at("playerId")));
        result.NextObjectId = ReadId(document.at("nextObjectId"));
#if defined(_DEBUG)
        if (document.contains("folders"))
        {
            result.NextFolderId = ReadId(document.at("nextFolderId"));
            Require(document.at("folders").is_array(), "folders must be an array.");
            for (const Json& folder : document.at("folders"))
            {
                const auto id = ReadId(folder.at("id"));
                SceneDefinition::Folder entry;
                entry.Name = folder.at("name").get<std::string>();
                if (folder.contains("parentId"))
                {
                    entry.ParentId = ReadId(folder.at("parentId"));
                }
                Require(!entry.Name.empty() && id < result.NextFolderId && result.Folders.emplace(id, entry).second, "Invalid folder.");
            }
            for (const auto& [id, folder] : result.Folders)
            {
                std::uint64_t parent = folder.ParentId;
                std::size_t depth = 0;
                while (parent)
                {
                    Require(result.Folders.contains(parent) && ++depth <= result.Folders.size(), "Invalid folder hierarchy.");
                    parent = result.Folders.at(parent).ParentId;
                }
            }
        }
#endif
        const bool hasEnvironment = document.contains("environment") || document.contains("dayNight");
        AreaEnvironmentSettings legacyEnvironment;
        if (hasEnvironment)
        {
            Require(!document.contains("fog") && !document.contains("backgroundColor"),
                "Move Level.fog and Level.backgroundColor into environment.profiles.");
            ReadEnvironment(document, result);
        }
        else if (document.contains("backgroundColor"))
        {
            legacyEnvironment.BackgroundColor = ReadColor(document, "backgroundColor", Color{});
        }
        if (document.contains("skyboxTexture"))
        {
            JsonData::Read(document, "skyboxTexture", result.SkyboxTexture, "Level");
            Require(!result.SkyboxTexture.empty(), "Level.skyboxTexture must be a non-empty path.");
        }
        if (document.contains("visualEffects"))
        {
            const std::string context = "Level.visualEffects";
            const Json& value = JsonData::Object(document, "visualEffects", "Level");
            JsonData::CheckKeys(value, {"skybox", "distanceFog", "heightFog", "dustNoise", "windParticles", "footprints",
                "terrainTextureBlend", "terrainDistanceDetail", "terrainSlopeShade", "terrainColorVariation", "buildingDust"}, false, context);
            if (hasEnvironment)
            {
                for (const char* key : {"skybox", "distanceFog", "heightFog", "dustNoise"})
                {
                    Require(!value.contains(key), context + "." + key + " belongs in environment.profiles.");
                }
            }
            JsonData::Read(value, "skybox", legacyEnvironment.IsSkyboxEnabled, context);
            JsonData::Read(value, "distanceFog", legacyEnvironment.IsDistanceFogEnabled, context);
            JsonData::Read(value, "heightFog", legacyEnvironment.IsHeightFogEnabled, context);
            JsonData::Read(value, "dustNoise", legacyEnvironment.IsDustNoiseEnabled, context);
            JsonData::Read(value, "windParticles", result.VisualEffects.IsWindParticlesEnabled, context);
            JsonData::Read(value, "footprints", result.VisualEffects.IsFootprintsEnabled, context);
            JsonData::Read(value, "terrainTextureBlend", result.VisualEffects.IsTerrainTextureBlendEnabled, context);
            JsonData::Read(value, "terrainDistanceDetail", result.VisualEffects.IsTerrainDistanceDetailEnabled, context);
            JsonData::Read(value, "terrainSlopeShade", result.VisualEffects.IsTerrainSlopeShadeEnabled, context);
            JsonData::Read(value, "terrainColorVariation", result.VisualEffects.IsTerrainColorVariationEnabled, context);
            if (value.contains("buildingDust"))
            {
                const std::string dustContext = context + ".buildingDust";
                const Json& dust = JsonData::Object(value, "buildingDust", context);
                JsonData::CheckKeys(dust, {"sideStrength", "topStrength", "width", "height"}, false, dustContext);
                BuildingDustSettings& settings = result.VisualEffects.BuildingDust;
                JsonData::ReadNonNegative(dust, "sideStrength", settings.SideStrength, dustContext);
                JsonData::ReadNonNegative(dust, "topStrength", settings.TopStrength, dustContext);
                Require(settings.SideStrength <= 100.0f, dustContext + ".sideStrength must be 0 to 100.");
                Require(settings.TopStrength <= 100.0f, dustContext + ".topStrength must be 0 to 100.");
                JsonData::ReadPositive(dust, "width", settings.Width, dustContext);
                JsonData::ReadPositive(dust, "height", settings.Height, dustContext);
            }
        }
        if (document.contains("wind"))
        {
            const std::string context = "Level.wind";
            const Json& value = JsonData::Object(document, "wind", "Level");
            JsonData::CheckKeys(value, {"directionDegrees", "speed", "dustNoiseInfluence", "sandInfluence",
                "rainInfluence", "snowInfluence", "effect"}, false, context);
            StageWindSettings& wind = result.Wind;
            JsonData::Read(value, "directionDegrees", wind.DirectionDegrees, context);
            JsonData::ReadNonNegative(value, "speed", wind.Speed, context);
            JsonData::ReadNonNegative(value, "dustNoiseInfluence", wind.DustNoiseInfluence, context);
            JsonData::ReadNonNegative(value, "sandInfluence", wind.SandInfluence, context);
            JsonData::ReadNonNegative(value, "rainInfluence", wind.RainInfluence, context);
            JsonData::ReadNonNegative(value, "snowInfluence", wind.SnowInfluence, context);
            if (value.contains("effect"))
            {
                JsonData::Read(value, "effect", wind.Effect, context);
                Require(!wind.Effect.empty(), context + ".effect must name a looping effect in assets/settings/particles.json.");
            }
        }
        if (document.contains("defaultWeather"))
        {
            result.DefaultWeather = ReadWeather(document, "defaultWeather", "Level");
        }
        if (!hasEnvironment)
        {
            legacyEnvironment.Fog = ReadFog(document, "Level", legacyEnvironment);
        }
        if (document.contains("boundary"))
        {
            const std::string context = "Level.boundary";
            const Json& value = JsonData::Object(document, "boundary", "Level");
            JsonData::CheckKeys(value, {"min", "max", "fallDeathHeight"}, true, context);
            const auto readXZ = [&context](const Json& point, const char* key)
            {
                Require(point.is_array() && point.size() == 2, context + "." + key + " must be [x, z].");
                return DirectX::SimpleMath::Vector2(Number(point[0]), Number(point[1]));
            };
            StageBoundarySettings boundary{readXZ(value.at("min"), "min"), readXZ(value.at("max"), "max")};
            Require(boundary.Min.x < boundary.Max.x && boundary.Min.y < boundary.Max.y,
                context + ".min must be smaller than max on both axes.");
            boundary.FallDeathHeight = Number(value.at("fallDeathHeight"));
            result.Boundary = boundary;
        }
        if (document.contains("defaultMinimap"))
        {
            // 小地図の画像は境界の内側だけを描く。
            Require(result.Boundary.has_value(), "Level.defaultMinimap requires Level.boundary.");
            result.DefaultMinimap = ReadMinimap(document, "defaultMinimap", "Level");
        }
        if (document.contains("training"))
        {
            const std::string context = "Level.training";
            const Json& value = JsonData::Object(document, "training", "Level");
            JsonData::CheckKeys(value, {"respawnSeconds"}, true, context);
            StageTrainingSettings training;
            JsonData::ReadNonNegative(value, "respawnSeconds", training.RespawnSeconds, context);
            result.Training = training;
        }
        std::set<std::string> objectIds;
        if (document.contains("markers"))
        {
            Require(document.at("markers").is_array(), "markers must be an array.");
            for (const Json& value : document.at("markers"))
            {
                JsonData::CheckKeys(value, {"id", "name", "position", "yawDegrees"}, true, "markers");
                const auto number = ReadId(value.at("id"));
                const std::string id = std::to_string(number);
                Require(number < result.NextObjectId && objectIds.insert(id).second, "Invalid marker ID: " + id);
                SceneDefinition::Marker& marker = result.Markers[id];
                marker.Name = value.at("name").get<std::string>();
                Require(!marker.Name.empty(), "Empty marker name: " + id);
                marker.Position = Vector(value.at("position"));
                marker.YawDegrees = Number(value.at("yawDegrees"));
            }
        }
        result.Objects = getObjects(document);
        std::size_t players = 0;
        for (const SceneObjectDefinition& definition : result.Objects)
        {
            Require(!definition.Id.empty() && std::stoull(definition.Id) < result.NextObjectId, "nextObjectId must exceed every object ID.");
#if defined(_DEBUG)
            Require(!definition.FolderId || result.Folders.contains(definition.FolderId), "Invalid folderId for " + definition.Id);
#endif
            Require(objectIds.insert(definition.Id).second, "Duplicate object ID: " + definition.Id);
            if (definition.Type == SceneObjectType::Lucian)
            {
                ++players;
                Require(definition.Id == result.PlayerId && definition.IsActive, "playerId must name the active Lucian.");
            }
        }
        Require(players == 1, "Level requires exactly one Lucian player.");
        std::string hierarchyError;
        if (!result.ValidateTransformHierarchy(hierarchyError))
        {
            throw std::runtime_error(hierarchyError);
        }
        ReadStageMechanisms(document, result, loadCutscene);
        // 機関を通さない演出でも参照中の物件を削除できないようにする。
        for (const std::string id : {"stage_intro", "title", "victory"})
        {
            const auto path = AssetPath::ResolveFilePath(CutsceneLoader::Path(result, id));
            const bool isGoalVictory = id == "victory" && std::ranges::any_of(result.Objects, [](const SceneObjectDefinition& object)
            {
                return object.IsActive && object.Type == SceneObjectType::Goal;
            });
            if (!isGoalVictory && !std::filesystem::exists(path)) continue;
            CutsceneDefinition clip;
            if (!loadCutscene(result, id, clip, error) || !CutsceneLoader::Prepare(clip, result, id == "victory", error)) return false;
            result.PreparedCutscenes.insert_or_assign(id, std::move(clip));
        }
        const nlohmann::json& camera = document.at("camera");
        Require(camera.is_object(), "camera must be an object.");
        result.DefaultCameraProfileId = camera.at("defaultProfileId").get<std::string>();
        result.CameraPosition = Vector(camera, "position", result.CameraPosition);
        result.CameraTarget = Vector(camera, "target", result.CameraTarget);
        const Vector3 view = result.CameraTarget - result.CameraPosition;
        Require(view.LengthSquared() > 1.0e-6f && view.Cross(Vector3::Up).LengthSquared() > 1.0e-6f,
            "Invalid initial camera view.");
        result.NearPlane = Range(camera, "nearPlane", result.NearPlane, 0.001f, 100000.0f);
        result.FarPlane = Range(camera, "farPlane", result.FarPlane, result.NearPlane, 1000000.0f);
        Require(result.FarPlane > result.NearPlane, "farPlane must exceed nearPlane.");
        Require(camera.at("profiles").is_object(), "camera.profiles must be an object.");
        for (const auto& [id, value] : camera.at("profiles").items())
        {
            Require(!id.empty(), "Camera profile ID must not be empty.");
            result.CameraProfiles.emplace(id, ReadCamera(value));
        }
        const nlohmann::json& lighting = document.at("lighting");
        Require(lighting.is_object(), "lighting must be an object.");
        result.DefaultLightingProfileId = lighting.at("defaultProfileId").get<std::string>();
        Require(lighting.contains("blendSeconds"), "lighting.blendSeconds is missing.");
        JsonData::ReadNonNegative(lighting, "blendSeconds", result.LightingBlendSeconds, "lighting");
        Require(lighting.at("profiles").is_object(), "lighting.profiles must be an object.");
        for (const auto& [id, value] : lighting.at("profiles").items())
        {
            Require(!id.empty(), "Lighting profile ID must not be empty.");
            AreaLightingSettings profile = ReadLighting(value);
            const std::string context = "lighting.profiles." + id;
            if (hasEnvironment)
            {
                Require(!value.contains("fog"), context + ".fog belongs in environment.profiles.");
                profile.Moonlight = ReadMoonlight(value, context);
            }
            else
            {
                // 旧形式では光源ごとに霧の上書きがあった。
                AreaEnvironmentSettings environment = legacyEnvironment;
                const FogSettings fog = ReadFog(value, context, environment);
                if (fog.Distance)
                {
                    environment.Fog.Distance = fog.Distance;
                }
                if (fog.HeightFog)
                {
                    environment.Fog.HeightFog = fog.HeightFog;
                }
                if (fog.DustNoise)
                {
                    environment.Fog.DustNoise = fog.DustNoise;
                }
                // 旧形式は昼夜の切り替えを無効のままにし、夜色の初期値には既存の色を使う。
                profile.Moonlight.NightAmbient = profile.Directional.Ambient.ToVector3();
                profile.Moonlight.NightShadow = profile.Toon.BodyToon.ShadowColor.ToVector3();
                profile.Moonlight.MoonColor = profile.Directional.Diffuse.ToVector3();
                environment.NightSky = environment.BackgroundColor.value_or(profile.Directional.Ambient).ToVector3();
                environment.NightSkyBrightness = 1.0f;
                environment.NightSurfaceSaturation = 1.0f;
                environment.NightSandTint = Vector3::One;
                environment.NightFog = environment.NightSky;
                environment.NightHeightFog = environment.Fog.HeightFog ? environment.Fog.HeightFog->Color : environment.NightSky;
                environment.NightDust = environment.Fog.DustNoise ? environment.Fog.DustNoise->Color : environment.NightSky;
                result.EnvironmentProfiles.emplace(id, environment);
            }
            result.LightingProfiles.emplace(id, std::move(profile));
        }
        if (!hasEnvironment)
        {
            result.DefaultEnvironmentProfileId = result.DefaultLightingProfileId;
            result.EnvironmentBlendSeconds = result.LightingBlendSeconds;
        }
        Require(result.CameraProfiles.contains(result.DefaultCameraProfileId), "Default camera profile was not found.");
        Require(result.LightingProfiles.contains(result.DefaultLightingProfileId), "Default lighting profile was not found.");
        result.DefaultMovementSettings = ReadMovement(document.value("defaultMovementSettings", Json::object()));
        if (document.contains("railPaths"))
        {
            const Json& railPaths = JsonData::Object(document, "railPaths", "stage");
            for (const auto& [id, value] : railPaths.items())
            {
                const std::string path = "railPaths." + id;
                Require(!id.empty() && value.is_array() && value.size() >= 2, path + " requires at least two points.");
                std::vector<Vector3> points;
                for (const Json& node : value)
                {
                    const Vector3 point = Vector(node);
                    if (!points.empty())
                    {
                        const Vector3 difference = point - points.back();
                        const float lengthSquared = difference.x * difference.x + difference.z * difference.z;
                        Require(std::isfinite(lengthSquared) && lengthSquared > 1.0e-6f,
                            path + " requires distinct consecutive points in XZ.");
                    }
                    points.push_back(point);
                }
                result.RailPaths.emplace(id, std::move(points));
            }
        }
        const nlohmann::json& areas = document.at("stageAreas");
        Require(areas.is_array(), "stageAreas must be an array.");
        std::set<std::string> areaIds;
        for (const nlohmann::json& value : areas)
        {
            Require(value.is_object(), "Area must be an object.");
            StageAreaDefinition area;
            area.Id = value.at("id").get<std::string>();
            Require(!area.Id.empty() && areaIds.insert(area.Id).second, "Empty or duplicate area ID: " + area.Id);
            area.Bounds.Min = Vector(value.at("bounds").at("min"));
            area.Bounds.Max = Vector(value.at("bounds").at("max"));
            Require(area.Bounds.Min.x <= area.Bounds.Max.x && area.Bounds.Min.y <= area.Bounds.Max.y &&
                area.Bounds.Min.z <= area.Bounds.Max.z, "Area min must not exceed max: " + area.Id);
            if (value.contains("priority"))
            {
                const nlohmann::json& priority = value.at("priority");
                Require(priority.is_number_integer() && priority.get<double>() >= std::numeric_limits<int>::min() &&
                    priority.get<double>() <= std::numeric_limits<int>::max(), "Invalid area priority: " + area.Id);
                area.Priority = priority.get<int>();
            }
            if (value.contains("weather"))
            {
                area.Weather = ReadWeather(value, "weather", "stageAreas." + area.Id);
            }
            area.CameraProfileId = value.value("cameraProfileId", "");
            area.LightingProfileId = value.value("lightingProfileId", "");
            Require(area.CameraProfileId.empty() || result.CameraProfiles.contains(area.CameraProfileId),
                "Unknown camera profile in area: " + area.Id);
            Require(area.LightingProfileId.empty() || result.LightingProfiles.contains(area.LightingProfileId),
                "Unknown lighting profile in area: " + area.Id);
            area.EnvironmentProfileId = hasEnvironment ? value.value("environmentProfileId", "") : area.LightingProfileId;
            Require(area.EnvironmentProfileId.empty() || result.EnvironmentProfiles.contains(area.EnvironmentProfileId),
                "Unknown environmentProfileId in area: " + area.Id);
            if (value.contains("environmentBlendSeconds"))
            {
                float seconds = 0.0f;
                JsonData::ReadNonNegative(value, "environmentBlendSeconds", seconds, "stageAreas." + area.Id);
                area.EnvironmentBlendSeconds = seconds;
            }
            if (value.contains("lightingBlendSeconds"))
            {
                float seconds = 0.0f;
                JsonData::ReadNonNegative(value, "lightingBlendSeconds", seconds, "stageAreas." + area.Id);
                area.LightingBlendSeconds = seconds;
                if (!hasEnvironment)
                {
                    area.EnvironmentBlendSeconds = seconds;
                }
            }
            if (value.contains("flyingEnemyHeight"))
            {
                float height = 0.0f;
                JsonData::ReadNonNegative(value, "flyingEnemyHeight", height, "stageAreas." + area.Id);
                area.FlyingEnemyHeight = height;
            }
            if (value.contains("minimap"))
            {
                Require(result.DefaultMinimap.has_value(), "stageAreas." + area.Id + ".minimap requires Level.defaultMinimap.");
                area.Minimap = ReadMinimap(value, "minimap", "stageAreas." + area.Id);
            }
            area.MovementSettings = ReadMovement(value.value("movementSettings", Json::object()));
            if (value.contains("requireGroundedEntry"))
            {
                JsonData::Read(value, "requireGroundedEntry", area.IsGroundedEntryRequired, "stageAreas." + area.Id);
            }
            area.RailPathId = value.value("railPathId", "");
            Require(area.RailPathId.empty() || result.RailPaths.contains(area.RailPathId),
                "Unknown railPathId in area: " + area.Id);
            result.StageAreas.push_back(std::move(area));
        }
        outDefinition = std::move(result);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool SceneDefinitionLoader::Decode(const nlohmann::json& document, const std::string& stagePath, SceneDefinition& outDefinition, std::string& error)
{
    const auto readObjects = [](const Json& stage)
    {
        const Json& objects = stage.at("objects");
        Require(objects.is_array(), "objects must be an array.");
        std::vector<SceneObjectDefinition> result;
        for (const Json& object : objects)
        {
            result.push_back(ReadObject(object));
        }
        return result;
    };
    return DecodeStage(document, stagePath, outDefinition, error, readObjects, CutsceneLoader::Load);
}

#if defined(_DEBUG)
SceneObjectDefinition SceneDefinitionLoader::DecodeObject(const nlohmann::json& object)
{
    return ReadObject(object);
}

bool SceneDefinitionLoader::DecodeEdited(const nlohmann::json& document, const std::vector<SceneObjectDefinition>& objects,
    const CutsceneSource& loadCutscene, const std::string& stagePath, SceneDefinition& outDefinition, std::string& error)
{
    return DecodeStage(document, stagePath, outDefinition, error, [&objects](const Json&) { return objects; }, loadCutscene);
}
#endif

bool SceneDefinitionLoader::LoadMainStage(std::string& outPath, SceneDefinition& outDefinition, std::string& error)
{
    const std::string path = "assets/settings/main_stage.json";
    try
    {
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::RequireFormatVersion(document, 1, path);
        JsonData::CheckKeys(document, {"formatVersion", "stagePath"}, true, path);
        std::string stagePath;
        JsonData::Read(document, "stagePath", stagePath, path);
        if (stagePath.empty()) JsonData::Fail(path + ".stagePath", "must not be empty.");
        if (!Load(stagePath, outDefinition, error)) return false;

        outPath = stagePath;
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool SceneDefinitionLoader::Load(const std::string& filePath, SceneDefinition& outDefinition, std::string& error)
{
    std::string resolved;
    if (!AssetPath::Resolve(filePath, resolved, error))
    {
        error = JsonData::DescribeError(filePath, error);
        return false;
    }

    try
    {
        if (Decode(JsonFile::Load(std::filesystem::path(std::u8string(resolved.begin(), resolved.end()))), filePath, outDefinition, error))
        {
            return true;
        }
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
    }
    error = JsonData::DescribeError(filePath, error);
    return false;
}
