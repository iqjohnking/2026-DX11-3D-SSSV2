#include "Tools/Editor/Scene/SceneDefinitionWriter.h"

#include <filesystem>
#include <stdexcept>
#include <utility>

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

    // ----- 値の書き出し -----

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
        case SceneObjectType::Goal: return "Goal";
        case SceneObjectType::StageBuilding: return "StageBuilding";
        }
        throw std::runtime_error("Invalid V2 object type.");
    }

    // ----- 区域設定の書き出し -----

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

    // 光源と Toon の設定を一つの JSON データにまとめる。
    Json WriteDistanceFog(const DistanceFogSettings& fog)
    {
        Json result = {{"start", Number(fog.Start)}, {"end", Number(fog.End)}, {"strength", Number(fog.Strength)}};
        if (fog.DustScale > 0.0f || fog.DustStrength > 0.0f)
        {
            result["dust"] = {{"strength", Number(fog.DustStrength)}, {"scale", Number(fog.DustScale)},
                {"speed", Number(fog.DustSpeed)}};
        }
        return result;
    }

    Json WriteDustVeil(const DustVeilSettings& veil)
    {
        return {{"color", JsonData::Numbers(veil.Color)}, {"strength", Number(veil.Strength)},
            {"height", Number(veil.Height)}, {"start", Number(veil.Start)}, {"streakScale", Number(veil.StreakScale)},
            {"speed", Number(veil.Speed)}};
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
        if (settings.DistanceFog)
        {
            result["distanceFog"] = WriteDistanceFog(*settings.DistanceFog);
        }
        if (settings.DustVeil)
        {
            result["dustVeil"] = WriteDustVeil(*settings.DustVeil);
        }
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
        objects.push_back({{"id", object.Id}, {"type", ObjectTypeName(object.Type)}, {"active", object.IsActive},
            {"transform", {{"position", Vector(object.InitialTransform.GetPosition())},
                {"rotationDegrees", Vector(object.InitialTransform.GetRotation() * (180.0f / DirectX::XM_PI))},
                {"scale", Vector(object.InitialTransform.GetScale())}}},
            {"properties", {{"size", Vector(object.Size)}, {"radius", Number(object.Radius)},
                {"bottomLength", Number(object.BottomLength)}, {"topLength", Number(object.TopLength)},
                {"topPosition", Number(object.TopPosition)}}}});
        if (!object.ParentId.empty())
        {
            objects.back()["parentId"] = object.ParentId;
        }
        if (IsTerrainType(object.Type) && !object.IsCollisionEnabled)
        {
            objects.back()["collisionEnabled"] = false;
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
        if (area.Weather)
        {
            areas.back()["weather"] = weatherKey(*area.Weather);
        }
        if (!area.RailPathId.empty())
        {
            areas.back()["railPathId"] = area.RailPathId;
        }
        if (area.LightingBlendSeconds)
        {
            areas.back()["lightingBlendSeconds"] = Number(*area.LightingBlendSeconds);
        }
    }
    Json document = {{"formatVersion", 2}, {"name", definition.Name}, {"playerId", definition.PlayerId},
        {"objects", std::move(objects)}, {"defaultMovementSettings", WriteMovement(definition.DefaultMovementSettings)},
        {"camera", {{"position", Vector(definition.CameraPosition)}, {"target", Vector(definition.CameraTarget)},
            {"nearPlane", Number(definition.NearPlane)}, {"farPlane", Number(definition.FarPlane)},
            {"defaultProfileId", definition.DefaultCameraProfileId}, {"profiles", std::move(cameras)}}},
        {"lighting", {{"defaultProfileId", definition.DefaultLightingProfileId},
            {"blendSeconds", Number(definition.LightingBlendSeconds)}, {"profiles", std::move(lighting)}}},
        {"stageAreas", std::move(areas)}};
    if (!definition.Mechanisms.empty())
    {
        Json mechanisms = Json::array();
        for (const StageMechanismDefinition& rule : definition.Mechanisms)
        {
            Json condition = {{"type", "defeatCount"}, {"count", rule.EnemyCount}};
            if (rule.ConditionType == StageMechanismDefinition::Condition::DefeatEnemies)
            {
                condition = {{"type", "defeatEnemies"}, {"enemyIds", rule.EnemyIds}};
            }
            const char* action = rule.ActionType == StageMechanismDefinition::Action::OpenDoor ? "openDoor" : "playCutscene";
            mechanisms.push_back({{"id", rule.Id}, {"condition", std::move(condition)},
                {"action", {{"type", action}, {"targetId", rule.TargetId}}}});
        }
        document["mechanisms"] = std::move(mechanisms);
    }
    if (!definition.Cutscenes.empty())
    {
        Json cutscenes = Json::array();
        for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
        {
            Json steps = Json::array();
            for (const StageCutsceneStep& step : cutscene.Steps)
            {
                switch (step.Type)
                {
                case StageCutsceneStep::Kind::Camera:
                    steps.push_back({{"type", "camera"}, {"position", Vector(step.CameraPosition)},
                        {"target", Vector(step.CameraTarget)}, {"blendSeconds", Number(step.Seconds)}});
                    break;
                case StageCutsceneStep::Kind::OpenDoor:
                    steps.push_back({{"type", "openDoor"}, {"doorId", step.DoorId}});
                    break;
                case StageCutsceneStep::Kind::WaitForDoor:
                    steps.push_back({{"type", "waitForDoor"}, {"doorId", step.DoorId}});
                    break;
                case StageCutsceneStep::Kind::Wait:
                    steps.push_back({{"type", "wait"}, {"seconds", Number(step.Seconds)}});
                    break;
                case StageCutsceneStep::Kind::CameraBack:
                    steps.push_back({{"type", "cameraBack"}, {"blendSeconds", Number(step.Seconds)}});
                    break;
                }
            }
            cutscenes.push_back({{"id", cutscene.Id}, {"skippable", cutscene.IsSkippable},
                {"steps", std::move(steps)}});
        }
        document["cutscenes"] = std::move(cutscenes);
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
    if (definition.BackgroundColor)
    {
        document["backgroundColor"] = WriteColor(*definition.BackgroundColor);
    }
    if (!definition.SkyboxTexture.empty())
    {
        document["skyboxTexture"] = definition.SkyboxTexture;
    }
    const StageVisualEffectsSettings& effects = definition.VisualEffects;
    if (effects != StageVisualEffectsSettings{})
    {
        document["visualEffects"] = {
            {"skybox", effects.IsSkyboxEnabled},
            {"distanceFog", effects.IsDistanceFogEnabled},
            {"fogDust", effects.IsFogDustEnabled},
            {"dustVeil", effects.IsDustVeilEnabled},
            {"windParticles", effects.IsWindParticlesEnabled},
            {"footprints", effects.IsFootprintsEnabled},
            {"terrainTextureBlend", effects.IsTerrainTextureBlendEnabled},
            {"terrainDistanceDetail", effects.IsTerrainDistanceDetailEnabled},
            {"terrainSlopeShade", effects.IsTerrainSlopeShadeEnabled},
            {"terrainColorVariation", effects.IsTerrainColorVariationEnabled}};
    }
    if (definition.DistanceFog)
    {
        document["distanceFog"] = WriteDistanceFog(*definition.DistanceFog);
    }
    if (definition.DustVeil)
    {
        document["dustVeil"] = WriteDustVeil(*definition.DustVeil);
    }
    document["defaultWeather"] = weatherKey(definition.DefaultWeather);
    if (definition.Wind)
    {
        document["wind"] = {{"directionDegrees", Number(definition.Wind->DirectionDegrees)}, {"effect", definition.Wind->Effect}};
    }
    if (definition.Boundary)
    {
        const StageBoundarySettings& boundary = *definition.Boundary;
        document["boundary"] = {{"min", Json::array({Number(boundary.Min.x), Number(boundary.Min.y)})},
            {"max", Json::array({Number(boundary.Max.x), Number(boundary.Max.y)})}};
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
        if (!SceneDefinitionLoader::Decode(nlohmann::json(document), checked, error)) return false;

        std::string resolved;
        if (!AssetPath::Resolve(filePath, resolved, error)) return false;

        const std::filesystem::path path = std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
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
