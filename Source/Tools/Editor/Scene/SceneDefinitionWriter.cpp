#include "Tools/Editor/Scene/SceneDefinitionWriter.h"

#include <filesystem>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Cutscene/CutsceneLoader.h"

#include "Camera/CameraInteractionSettingsLoader.h"

#include "File/JsonData.h"
#include "File/JsonFile.h"

#include "File/AssetPath.h"

#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Definition/SceneDefinitionLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 書いた順に鍵を並べ、読み込み側の項目順と同じ順で保存する。
    using Json = nlohmann::ordered_json;
    using JsonData::Number;

    std::uint64_t NumericId(const std::string& id)
    {
        if (id.empty()) return 0;
        const auto value = std::stoull(id);
        if (std::to_string(value) != id)
        {
            throw std::runtime_error("Invalid numeric object ID: " + id);
        }
        return value;
    }

    Json WriteIds(const std::vector<std::string>& ids)
    {
        Json result = Json::array();
        for (const std::string& id : ids)
        {
            result.push_back(NumericId(id));
        }
        return result;
    }

    Json Vector(const Vector3& value)
    {
        return Json::array({Number(value.x), Number(value.y), Number(value.z)});
    }

    Json WriteColor(const Color& value)
    {
        return Json::array({Number(value.x), Number(value.y), Number(value.z), Number(value.w)});
    }

    const char* ObjectTypeName(SceneObjectType type)
    {
        switch (type)
        {
        case SceneObjectType::StageGround: return "StageGround";
        case SceneObjectType::StageDoor: return "StageDoor";
        case SceneObjectType::StagePlatform: return "StagePlatform";
        case SceneObjectType::StageRamp: return "StageRamp";
        case SceneObjectType::StageCylinder: return "StageCylinder";
        case SceneObjectType::Lucian: return "Lucian";
        case SceneObjectType::EnemyRobot: return "EnemyRobot";
        case SceneObjectType::EnemyRobotRanged: return "EnemyRobotRanged";
        case SceneObjectType::EnemyRobotFlying: return "EnemyRobotFlying";
        case SceneObjectType::EnemyRobotBoss: return "EnemyRobotBoss";
        case SceneObjectType::Goal: return "Goal";
        case SceneObjectType::Checkpoint: return "Checkpoint";
        case SceneObjectType::StageBuilding: return "StageBuilding";
        }
        throw std::runtime_error("Invalid V2 object type.");
    }

    // ----- 区域設定の書き出し -----

    Json WriteMinimap(const StageMinimapSettings& settings)
    {
        return {{"minFloorHeight", Number(settings.MinFloorHeight)}, {"maxFloorHeight", Number(settings.MaxFloorHeight)},
            {"sandWalkable", settings.IsSandWalkable}};
    }

    // 受け取った移動設定を JSON データに変換する。
    Json WriteMovement(const AreaMovementSettings& settings)
    {
        const char* mode = nullptr;
        switch (settings.Mode)
        {
        case AreaMovementMode::Free3D: mode = "Free3D"; break;
        case AreaMovementMode::SideAxis: mode = "SideAxis"; break;
        case AreaMovementMode::TopDown2D: mode = "TopDown2D"; break;
        case AreaMovementMode::Rail: mode = "Rail"; break;
        }
        if (!mode)
        {
            throw std::runtime_error("Invalid area movement mode.");
        }
        Json movement = {{"mode", mode}, {"moveAxis", Vector(settings.MoveAxis)},
            {"railPoint", Vector(settings.RailPoint)}, {"railAxis", Vector(settings.RailAxis)},
            {"enableRailAlign", settings.IsRailAlignmentEnabled}, {"railAlignSpeed", Number(settings.RailAlignSpeed)},
            {"directionHoldSeconds", Number(settings.DirectionHoldSeconds)},
            {"directionHoldBreakAngleDegrees", Number(settings.DirectionHoldBreakAngleDegrees)}};
        if (settings.IsSideAxisHorizontalInputEnabled)
        {
            movement["enableSideAxisHorizontalInput"] = true;
        }
        return movement;
    }

    // 受け取ったカメラ設定を JSON データに変換する。
    Json WriteCamera(const AreaCameraSettings& settings)
    {
        if (settings.Mode != AreaCameraMode::Orbit && settings.Mode != AreaCameraMode::FixedAngle)
        {
            throw std::runtime_error("Invalid area camera mode.");
        }
        const char* input = nullptr;
        switch (settings.InputMode)
        {
        case AreaCameraInputMode::Orbit: input = "Orbit"; break;
        case AreaCameraInputMode::LookAhead: input = "LookAhead"; break;
        case AreaCameraInputMode::None: input = "None"; break;
        }
        if (!input)
        {
            throw std::runtime_error("Invalid area camera input mode.");
        }
        if (settings.LookAheadSpace != AreaLookAheadSpace::CameraLocal &&
            settings.LookAheadSpace != AreaLookAheadSpace::WorldXZ)
        {
            throw std::runtime_error("Invalid look-ahead space.");
        }
        const GameplayCameraControllerSettings& controller = settings.Controller;
        const SpringArmSettings& arm = settings.Arm;
        Json camera = {{"mode", (settings.Mode == AreaCameraMode::Orbit) ? "Orbit" : "FixedAngle"},
            {"inputMode", input}, {"fieldOfViewDegrees", Number(settings.FieldOfViewDegrees)},
            {"yawDegrees", Number(settings.YawDegrees)}, {"pitchDegrees", Number(settings.PitchDegrees)},
            {"angleSmoothSpeed", Number(settings.AngleSmoothSpeed)},
            {"fieldOfViewSmoothSpeed", Number(settings.FieldOfViewSmoothSpeed)},
            {"yawSpeedDegrees", Number(controller.YawSpeedDegrees)}, {"pitchSpeedDegrees", Number(controller.PitchSpeedDegrees)},
            {"mouseRadiansPerPixel", Number(controller.MouseRadiansPerPixel)},
            {"mouseTurnEaseInSeconds", Number(controller.MouseTurnEaseInSeconds)},
            {"minPitchDegrees", Number(controller.MinPitchDegrees)}, {"maxPitchDegrees", Number(controller.MaxPitchDegrees)},
            {"initialPitchDegrees", Number(controller.InitialPitchDegrees)},
            {"resetSeconds", Number(controller.ResetSeconds)},
            {"invertX", controller.IsXInverted}, {"invertY", controller.IsYInverted},
            {"lookAtOffset", Vector(controller.LookAtOffset)},
            {"viewPitchOffsetDegrees", Number(controller.ViewPitchOffsetDegrees)},
            {"arm", {{"length", Number(arm.ArmLength)}, {"targetOffset", Vector(arm.TargetOffset)},
                {"socketOffset", Vector(arm.SocketOffset)}, {"positionLagSpeed", Number(arm.PositionLagSpeed)},
                {"deadZoneRadius", Number(arm.DeadZoneRadius)}, {"focusCentering", Number(arm.FocusCentering)},
                {"collisionEnabled", arm.IsCollisionEnabled}, {"collisionMargin", Number(arm.CollisionMargin)},
                {"recoverSpeed", Number(arm.RecoverSpeed)}}},
            {"lookAheadSpace", (settings.LookAheadSpace == AreaLookAheadSpace::WorldXZ) ? "WorldXZ" : "CameraLocal"},
            {"lookAheadMaxOffset", Json::array({Number(settings.LookAheadMaxOffset.x), Number(settings.LookAheadMaxOffset.y)})},
            {"lookAheadSmoothSpeed", Number(settings.LookAheadSmoothSpeed)}};
        if (settings.PositionYaw)
        {
            const CameraPositionYawSettings& yaw = *settings.PositionYaw;
            camera["positionYaw"] = {
                {"start", Vector(yaw.Start)}, {"end", Vector(yaw.End)}, {"endYawDegrees", Number(yaw.EndYawDegrees)}};
        }
        return camera;
    }

    // Toon の陰影設定を JSON データに変換する。
    Json WriteToonArea(const ToonAreaSettings& settings)
    {
        return {{"shadowColor", WriteColor(settings.ShadowColor)},
            {"shadowThreshold", Number(settings.ShadowThreshold)}, {"shadowSmoothness", Number(settings.ShadowSmoothness)},
            {"minLight", Number(settings.MinLight)}};
    }

    void WriteFog(Json& object, const FogSettings& fog)
    {
        if (fog.Distance)
        {
            const DistanceFogSettings& distance = *fog.Distance;
            object["fog"]["distance"] = {{"start", Number(distance.Start)}, {"end", Number(distance.End)},
                {"strength", Number(distance.Strength)}};
        }
        if (fog.HeightFog)
        {
            const HeightFogSettings& heightFog = *fog.HeightFog;
            object["fog"]["heightFog"] = {{"color", JsonData::Numbers(heightFog.Color)}, {"density", Number(heightFog.Density)},
                {"heightFalloff", Number(heightFog.HeightFalloff)}, {"startDistance", Number(heightFog.StartDistance)},
                {"maxOpacity", Number(heightFog.MaxOpacity)}, {"skyDistance", Number(heightFog.SkyDistance)}};
        }
        if (fog.DustNoise)
        {
            const DustNoiseSettings& noise = *fog.DustNoise;
            object["fog"]["dustNoise"] = {{"color", JsonData::Numbers(noise.Color)}, {"strength", Number(noise.Strength)},
                {"startDistance", Number(noise.StartDistance)}, {"scale", Number(noise.Scale)}, {"stretch", Number(noise.Stretch)}};
        }
    }

    Json WriteLighting(const AreaLightingSettings& settings)
    {
        const Vector4& direction = settings.Directional.Direction;
        Json result = {{"directional", {{"ambient", WriteColor(settings.Directional.Ambient)},
            {"diffuse", WriteColor(settings.Directional.Diffuse)},
            {"direction", Json::array({Number(direction.x), Number(direction.y), Number(direction.z)})}}},
            {"toon", {{"body", WriteToonArea(settings.Toon.BodyToon)},
                {"face", WriteToonArea(settings.Toon.FaceToon)}}}};
        // 上書きしない霧は書かず、関卡の霧を使わせる。
        const MoonlightSettings& moon = settings.Moonlight;
        result["moonlight"] = {
            {"moonYawDegrees", Number(moon.MoonYawDegrees)},
            {"moonPitchDegrees", Number(moon.MoonPitchDegrees)},
            {"moonIntensity", Number(moon.MoonIntensity)},
            {"moonColor", Vector(moon.MoonColor)},
            {"nightShadow", Vector(moon.NightShadow)},
            {"nightAmbient", Vector(moon.NightAmbient)}};
        return result;
    }
}

// ===== 書き出し =====

// オブジェクト・Area・各設定をまとめて、ステージ全体の JSON データを作る。
nlohmann::ordered_json SceneDefinitionWriter::Encode(const SceneDefinition& definition)
{
    Json objects = Json::array();
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        objects.push_back({{"id", NumericId(object.Id)}, {"name", object.Name}, {"type", ObjectTypeName(object.Type)}, {"active", object.IsActive},
            {"transform", {{"position", Vector(object.InitialTransform.GetPosition())},
                {"rotationDegrees", Vector(object.InitialTransform.GetRotation() * (180.0f / DirectX::XM_PI))},
                {"scale", Vector(object.InitialTransform.GetScale())}}},
            {"properties", {{"size", Vector(object.Size)}}}});
        if (object.Type == SceneObjectType::StageCylinder)
        {
            objects.back()["properties"]["radius"] = Number(object.Radius);
        }
        else if (object.Type == SceneObjectType::StageRamp)
        {
            Json& properties = objects.back()["properties"];
            properties["bottomLength"] = Number(object.BottomLength);
            properties["topLength"] = Number(object.TopLength);
            properties["topPosition"] = Number(object.TopPosition);
        }
        if (object.FolderId)
        {
            objects.back()["folderId"] = object.FolderId;
        }
        if (!object.ParentId.empty())
        {
            objects.back()["parentId"] = NumericId(object.ParentId);
        }
        if (IsTerrainType(object.Type) && !object.IsCollisionEnabled)
        {
            objects.back()["collisionEnabled"] = false;
        }
        if (object.IsSummoned)
        {
            objects.back()["summoned"] = true;
        }
        if (object.Type == SceneObjectType::StageBuilding)
        {
            objects.back()["properties"]["buildingIndex"] = object.BuildingIndex;
        }
        if (object.Door)
        {
            const StageDoorDefinition& door = *object.Door;
            Json positions = Json::array();
            for (const Vector3& position : door.SmokePositions)
            {
                positions.push_back(Vector(position));
            }
            objects.back()["properties"]["door"] = {{"openSeconds", Number(door.OpenSeconds)},
                {"dropDistance", Number(door.DropDistance)}, {"shakeDistance", Number(door.ShakeDistance)},
                {"shakeFrequency", Number(door.ShakeFrequency)}, {"smokeEffect", door.SmokeEffect},
                {"smokePositions", std::move(positions)}};
            if (door.StartsOpen)
            {
                objects.back()["properties"]["door"]["startsOpen"] = true;
            }
        }
        if (object.IsCollisionOnly)
        {
            objects.back()["properties"]["collisionOnly"] = true;
        }
        if (object.PlatformAtlas)
        {
            const AtlasCellRect& top = object.PlatformAtlas->Top;
            const AtlasCellRect& sides = object.PlatformAtlas->Sides;
            objects.back()["properties"]["platformAtlas"] = {
                {"top", {top.Left, top.Top, top.Right, top.Bottom}},
                {"sides", {sides.Left, sides.Top, sides.Right, sides.Bottom}},
                {"unitsPerCell", Number(object.PlatformAtlas->UnitsPerCell)}};
        }
        if (!object.Heightmap.empty())
        {
            objects.back()["properties"]["heightmap"] = object.Heightmap;
        }
        if (!object.DiffuseTexture.empty())
        {
            objects.back()["properties"]["diffuseTexture"] = object.DiffuseTexture;
        }
        if (object.TerrainBlend)
        {
            const TerrainBlendSettings& blend = *object.TerrainBlend;
            objects.back()["properties"]["terrainBlend"] = {
                {"texture", blend.Texture}, {"maskScale", Number(blend.MaskScale)},
                {"maskLow", Number(blend.MaskLow)}, {"maskHigh", Number(blend.MaskHigh)},
                {"opacity", Number(blend.Opacity)},
                {"distanceStart", Number(blend.DistanceStart)}, {"distanceEnd", Number(blend.DistanceEnd)},
                {"farUvScale", Number(blend.FarUvScale)},
                {"slopeShadeLow", Number(blend.SlopeShadeLow)}, {"slopeShadeHigh", Number(blend.SlopeShadeHigh)},
                {"slopeShadeStrength", Number(blend.SlopeShadeStrength)}};
            // 既定値の項目は書かず、使っていない関卡のファイルを変えない。
            if (blend.SlopeShadeTint != DirectX::SimpleMath::Vector3::One)
            {
                objects.back()["properties"]["terrainBlend"]["slopeShadeTint"] = JsonData::Numbers(blend.SlopeShadeTint);
            }
            if (blend.VariationStrength > 0.0f)
            {
                objects.back()["properties"]["terrainBlend"]["colorVariation"] = {
                    {"scale", Number(blend.VariationScale)}, {"strength", Number(blend.VariationStrength)},
                    {"heightLow", Number(blend.VariationHeightLow)}, {"heightHigh", Number(blend.VariationHeightHigh)},
                    {"lowTint", JsonData::Numbers(blend.VariationLowTint)}, {"highTint", JsonData::Numbers(blend.VariationHighTint)}};
            }
        }
        CameraInteractionSettingsLoader::Write(objects.back()["cameraInteraction"], object.CameraInteraction);
        if (object.Appearance)
        {
            const SceneObjectAppearanceSettings& appearance = *object.Appearance;
            objects.back()["appearance"] = {{"tint", WriteColor(appearance.Tint)}};
        }
    }
    Json cameras = Json::object();
    for (const auto& [id, settings] : definition.CameraProfiles)
    {
        cameras[id] = WriteCamera(settings);
    }
    Json lighting = Json::object();
    for (const auto& [id, settings] : definition.LightingProfiles)
    {
        lighting[id] = WriteLighting(settings);
    }
    Json environments = Json::object();
    for (const auto& [id, profile] : definition.EnvironmentProfiles)
    {
        Json entry = {
            {"skybox", profile.IsSkyboxEnabled},
            {"distanceFog", profile.IsDistanceFogEnabled},
            {"heightFog", profile.IsHeightFogEnabled},
            {"dustNoise", profile.IsDustNoiseEnabled},
            {"nightSurfaceSaturation", Number(profile.NightSurfaceSaturation)},
            {"nightSky", Vector(profile.NightSky)},
            {"nightSkyBrightness", Number(profile.NightSkyBrightness)},
            {"nightFog", Vector(profile.NightFog)},
            {"nightHeightFog", Vector(profile.NightHeightFog)},
            {"nightDust", Vector(profile.NightDust)},
            {"nightSandTint", Vector(profile.NightSandTint)}};
        if (profile.BackgroundColor)
        {
            entry["backgroundColor"] = WriteColor(*profile.BackgroundColor);
        }
        WriteFog(entry, profile.Fog);
        environments[id] = std::move(entry);
    }
    const auto weatherKey = [](StageWeather weather) -> const char*
    {
        for (const StageWeatherType& type : kStageWeatherTypes)
        {
            if (type.Type == weather) return type.Key;
        }
        throw std::runtime_error("Invalid stage weather.");
    };
    Json areas = Json::array();
    for (const StageAreaDefinition& area : definition.StageAreas)
    {
        areas.push_back({{"id", area.Id}, {"priority", area.Priority},
            {"bounds", {{"min", Vector(area.Bounds.Min)}, {"max", Vector(area.Bounds.Max)}}},
            {"cameraProfileId", area.CameraProfileId}, {"lightingProfileId", area.LightingProfileId},
            {"movementSettings", WriteMovement(area.MovementSettings)}});
        if (!area.EnvironmentProfileId.empty())
        {
            areas.back()["environmentProfileId"] = area.EnvironmentProfileId;
        }
        if (area.EnvironmentBlendSeconds)
        {
            areas.back()["environmentBlendSeconds"] = Number(*area.EnvironmentBlendSeconds);
        }
        if (area.Weather)
        {
            areas.back()["weather"] = weatherKey(*area.Weather);
        }
        if (area.IsGroundedEntryRequired)
        {
            areas.back()["requireGroundedEntry"] = true;
        }
        if (!area.RailPathId.empty())
        {
            areas.back()["railPathId"] = area.RailPathId;
        }
        if (area.LightingBlendSeconds)
        {
            areas.back()["lightingBlendSeconds"] = Number(*area.LightingBlendSeconds);
        }
        if (area.FlyingEnemyHeight)
        {
            areas.back()["flyingEnemyHeight"] = Number(*area.FlyingEnemyHeight);
        }
        if (area.Minimap)
        {
            areas.back()["minimap"] = WriteMinimap(*area.Minimap);
        }
    }
    Json document = {{"formatVersion", 3}, {"name", definition.Name}, {"nextObjectId", definition.NextObjectId},
        {"playerId", NumericId(definition.PlayerId)},
        {"objects", std::move(objects)}, {"defaultMovementSettings", WriteMovement(definition.DefaultMovementSettings)},
        {"camera", {{"position", Vector(definition.CameraPosition)}, {"target", Vector(definition.CameraTarget)},
            {"nearPlane", Number(definition.NearPlane)}, {"farPlane", Number(definition.FarPlane)},
            {"defaultProfileId", definition.DefaultCameraProfileId}, {"profiles", std::move(cameras)}}},
        {"lighting", {{"defaultProfileId", definition.DefaultLightingProfileId},
            {"blendSeconds", Number(definition.LightingBlendSeconds)}, {"profiles", std::move(lighting)}}},
        {"dayNight", {{"startDegrees", Number(definition.DayNight.StartDegrees)}, {"nightDegrees", Number(definition.DayNight.NightDegrees)}}},
        {"environment", {{"defaultProfileId", definition.DefaultEnvironmentProfileId},
            {"blendSeconds", Number(definition.EnvironmentBlendSeconds)}, {"profiles", std::move(environments)}}},
        {"stageAreas", std::move(areas)}};
    for (const auto& [id, marker] : definition.Markers)
    {
        document["markers"].push_back({{"id", NumericId(id)}, {"name", marker.Name}, {"position", Vector(marker.Position)},
            {"yawDegrees", Number(marker.YawDegrees)}});
    }
    if (definition.NextFolderId > 1)
    {
        document["nextFolderId"] = definition.NextFolderId;
        Json folders = Json::array();
        for (const auto& [id, folder] : definition.Folders)
        {
            folders.push_back({{"id", id}, {"name", folder.Name}});
            if (folder.ParentId)
            {
                folders.back()["parentId"] = folder.ParentId;
            }
        }
        document["folders"] = std::move(folders);
    }
    if (!definition.Mechanisms.empty())
    {
        Json mechanisms = Json::array();
        for (const StageMechanismDefinition& rule : definition.Mechanisms)
        {
            Json condition = {{"type", "defeatCount"}, {"count", rule.EnemyCount}};
            if (rule.ConditionType == StageMechanismDefinition::Condition::DefeatEnemies)
            {
                condition = {{"type", "defeatEnemies"}, {"enemyIds", WriteIds(rule.EnemyIds)}};
            }
            else if (rule.ConditionType == StageMechanismDefinition::Condition::ReachCheckpoint)
            {
                condition = {{"type", "reachCheckpoint"}, {"checkpointId", NumericId(rule.CheckpointId)}};
            }
            Json action;
            switch (rule.ActionType)
            {
            case StageMechanismDefinition::Action::OpenDoor: action = {{"type", "openDoor"}, {"targetId", NumericId(rule.TargetId)}}; break;
            case StageMechanismDefinition::Action::PlayCutscene: action = {{"type", "playCutscene"}, {"targetId", rule.TargetId}}; break;
            case StageMechanismDefinition::Action::SummonEnemies: action = {{"type", "summonEnemies"}, {"enemyIds", WriteIds(rule.SummonIds)}}; break;
            case StageMechanismDefinition::Action::Victory: action = {{"type", "victory"}, {"targetId", rule.TargetId}}; break;
            }
            mechanisms.push_back({{"id", rule.Id}, {"condition", std::move(condition)}, {"action", std::move(action)}});
        }
        document["mechanisms"] = std::move(mechanisms);
    }
    if (!definition.RailPaths.empty())
    {
        Json paths = Json::object();
        for (const auto& [id, points] : definition.RailPaths)
        {
            Json nodes = Json::array();
            for (const Vector3& point : points)
            {
                nodes.push_back(Vector(point));
            }
            paths[id] = std::move(nodes);
        }
        document["railPaths"] = std::move(paths);
    }
    if (!definition.SkyboxTexture.empty())
    {
        document["skyboxTexture"] = definition.SkyboxTexture;
    }
    const StageVisualEffectsSettings& effects = definition.VisualEffects;
    if (effects != StageVisualEffectsSettings{})
    {
        document["visualEffects"] = {
            {"windParticles", effects.IsWindParticlesEnabled},
            {"footprints", effects.IsFootprintsEnabled},
            {"terrainTextureBlend", effects.IsTerrainTextureBlendEnabled},
            {"terrainDistanceDetail", effects.IsTerrainDistanceDetailEnabled},
            {"terrainSlopeShade", effects.IsTerrainSlopeShadeEnabled},
            {"terrainColorVariation", effects.IsTerrainColorVariationEnabled},
            {"buildingDust", {{"sideStrength", Number(effects.BuildingDust.SideStrength)},
                {"topStrength", Number(effects.BuildingDust.TopStrength)}, {"width", Number(effects.BuildingDust.Width)},
                {"height", Number(effects.BuildingDust.Height)}}}};
    }
    document["defaultWeather"] = weatherKey(definition.DefaultWeather);
    const StageWindSettings& wind = definition.Wind;
    if (wind != StageWindSettings{})
    {
        document["wind"] = {{"directionDegrees", Number(wind.DirectionDegrees)}, {"speed", Number(wind.Speed)},
            {"dustNoiseInfluence", Number(wind.DustNoiseInfluence)}, {"sandInfluence", Number(wind.SandInfluence)},
            {"rainInfluence", Number(wind.RainInfluence)}, {"snowInfluence", Number(wind.SnowInfluence)}};
        if (!wind.Effect.empty())
        {
            document["wind"]["effect"] = wind.Effect;
        }
    }
    if (definition.Boundary)
    {
        const StageBoundarySettings& boundary = *definition.Boundary;
        document["boundary"] = {{"min", Json::array({Number(boundary.Min.x), Number(boundary.Min.y)})},
            {"max", Json::array({Number(boundary.Max.x), Number(boundary.Max.y)})}};
    }
    if (definition.DefaultMinimap)
    {
        document["defaultMinimap"] = WriteMinimap(*definition.DefaultMinimap);
    }
    if (definition.Training)
    {
        document["training"] = {{"respawnSeconds", Number(definition.Training->RespawnSeconds)}};
    }
    return document;
}

// 配置と既存ファイルを検証し、JsonFile でファイルへ書き込む。
bool SceneDefinitionWriter::Save(const std::string& filePath, const SceneDefinition& definition, std::string& error)
{
    try
    {
        const Json document = Encode(definition);
        SceneDefinition checked;
        // 検証は読み込みと同じ形式で行う。項目順は検証結果に影響しない。
        if (!SceneDefinitionLoader::Decode(nlohmann::json(document), definition.StagePath, checked, error)) return false;

        std::string resolved;
        if (!AssetPath::Resolve(filePath, resolved, error)) return false;

        const std::filesystem::path path = std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
        const auto folder = path.parent_path();
        if (path.extension() != ".json" || _wcsnicmp(path.filename().c_str(), L"cutscene_", 9) == 0 ||
            folder == AssetPath::ResolveFilePath("assets/stage"))
        {
            error = "Use assets/stage/<stage>/<stage>.json. The cutscene_ prefix is reserved.";
            return false;
        }
        // 別名保存では未使用分も含め、保存済みの演出を独立したフォルダーに複製する。
        const bool isNew = definition.StagePath.empty();
        const auto source = isNew ? AssetPath::ResolveFilePath("assets/cutscene") : AssetPath::ResolveFilePath(definition.StagePath);
        if (isNew || source != path)
        {
            if (std::filesystem::exists(folder) && !std::filesystem::is_empty(folder))
            {
                error = "Choose an empty folder for the new stage.";
                return false;
            }
            // 読めない演出が一つでもあれば、コピー先には何も作らない。
            std::vector<std::pair<std::filesystem::path, Json>> copies;
            for (const auto& entry : std::filesystem::directory_iterator(isNew ? source : source.parent_path()))
            {
                const auto& file = entry.path();
                if (!entry.is_regular_file() || file.extension() != ".json" || !file.filename().native().starts_with(L"cutscene_")) continue;
                const auto stem = file.stem().u8string();
                const std::string id(stem.begin() + 9, stem.end());
                // 未使用の演出も、コピー先で参照できる内容か先に調べる。
                if (!checked.PreparedCutscenes.contains(id))
                {
                    CutsceneDefinition clip;
                    if (!CutsceneLoader::Load(checked, id, clip, error)) return false;
                    if (!CutsceneLoader::Prepare(clip, checked, CutsceneLoader::IsVictory(checked, clip), error)) return false;
                }
                copies.emplace_back(folder / file.filename(), JsonFile::LoadOrdered(file));
            }
            // 空の保存先に今回作った演出だけを戻す。元のステージやフォルダーには触らない。
            std::size_t written = 0;
            try
            {
                for (const auto& [destination, clip] : copies)
                {
                    JsonFile::Save(destination, clip);
                    ++written;
                }
                JsonFile::Save(path, document);
            }
            catch (const std::exception& exception)
            {
                error = exception.what();
                for (std::size_t index = 0; index < written; ++index)
                {
                    std::error_code ec;
                    std::filesystem::remove(copies[index].first, ec);
                    if (ec)
                    {
                        error += " Could not remove an incomplete copy: " + ec.message();
                    }
                }
                return false;
            }
            error.clear();
            return true;
        }
        // 壊れた元ファイルは残し、別名で保存できるようにする。
        if (std::filesystem::exists(path) && !SceneDefinitionLoader::Load(resolved, checked, error)) return false;

        JsonFile::Save(path, document);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
