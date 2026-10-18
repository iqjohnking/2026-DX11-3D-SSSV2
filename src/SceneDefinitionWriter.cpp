#include "SceneDefinitionWriter.h"

#include <filesystem>
#include <stdexcept>
#include <utility>
#include "JsonFile.h"
#include "ResourceManager.h"
#include "SceneDefinitionLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    using Json = nlohmann::json;

    Json Vector(const Vector3& value)
    {
        return Json::array({value.x, value.y, value.z});
    }

    Json WriteColor(const Color& value)
    {
        return Json::array({value.x, value.y, value.z, value.w});
    }

    const char* ObjectTypeName(SceneObjectType type)
    {
        switch (type)
        {
        case SceneObjectType::StageGround: return "StageGround";
        case SceneObjectType::StagePlatform: return "StagePlatform";
        case SceneObjectType::StageRamp: return "StageRamp";
        case SceneObjectType::StageCylinder: return "StageCylinder";
        case SceneObjectType::Lucian: return "Lucian";
        case SceneObjectType::EnemyRobot: return "EnemyRobot";
        }
        throw std::runtime_error("Invalid V2 object type.");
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
        if (!mode) throw std::runtime_error("Invalid area movement mode.");
        return {{"mode", mode}, {"moveAxis", Vector(settings.MoveAxis)},
            {"railPoint", Vector(settings.RailPoint)}, {"railAxis", Vector(settings.RailAxis)},
            {"enableRailAlign", settings.EnableRailAlign}, {"railAlignSpeed", settings.RailAlignSpeed},
            {"directionHoldSeconds", settings.DirectionHoldSeconds},
            {"directionHoldBreakAngleDegrees", settings.DirectionHoldBreakAngleDegrees}};
    }

    // 受け取ったカメラ設定を JSON データに変換する。
    Json WriteCamera(const AreaCameraSettings& settings)
    {
        if (settings.Mode != AreaCameraMode::Orbit && settings.Mode != AreaCameraMode::FixedAngle)
            throw std::runtime_error("Invalid area camera mode.");
        const char* input = nullptr;
        switch (settings.InputMode)
        {
        case AreaCameraInputMode::Orbit: input = "Orbit"; break;
        case AreaCameraInputMode::LookAhead: input = "LookAhead"; break;
        case AreaCameraInputMode::None: input = "None"; break;
        }
        if (!input) throw std::runtime_error("Invalid area camera input mode.");
        if (settings.LookAheadSpace != AreaLookAheadSpace::CameraLocal &&
            settings.LookAheadSpace != AreaLookAheadSpace::WorldXZ)
            throw std::runtime_error("Invalid look-ahead space.");
        const GameplayCameraControllerSettings& controller = settings.Controller;
        const CameraArmSettings& arm = settings.Arm;
        return {{"mode", (settings.Mode == AreaCameraMode::Orbit) ? "Orbit" : "FixedAngle"},
            {"inputMode", input}, {"fieldOfViewDegrees", settings.FieldOfViewDegrees},
            {"yawDegrees", settings.YawDegrees}, {"pitchDegrees", settings.PitchDegrees},
            {"angleSmoothSpeed", settings.AngleSmoothSpeed},
            {"fieldOfViewSmoothSpeed", settings.FieldOfViewSmoothSpeed},
            {"yawSpeedDegrees", controller.YawSpeedDegrees}, {"pitchSpeedDegrees", controller.PitchSpeedDegrees},
            {"mouseRadiansPerPixel", controller.MouseRadiansPerPixel},
            {"minPitchDegrees", controller.MinPitchDegrees}, {"maxPitchDegrees", controller.MaxPitchDegrees},
            {"initialPitchDegrees", controller.InitialPitchDegrees},
            {"invertX", controller.InvertX}, {"invertY", controller.InvertY},
            {"lookAtOffset", Vector(controller.LookAtOffset)},
            {"arm", {{"length", arm.ArmLength}, {"targetOffset", Vector(arm.TargetOffset)},
                {"socketOffset", Vector(arm.SocketOffset)}, {"positionLagSpeed", arm.PositionLagSpeed},
                {"collisionEnabled", arm.CollisionEnabled}, {"collisionMargin", arm.CollisionMargin},
                {"recoverSpeed", arm.RecoverSpeed}}},
            {"lookAheadSpace", (settings.LookAheadSpace == AreaLookAheadSpace::WorldXZ) ? "WorldXZ" : "CameraLocal"},
            {"lookAheadMaxOffset", Json::array({settings.LookAheadMaxOffset.x, settings.LookAheadMaxOffset.y})},
            {"lookAheadSmoothSpeed", settings.LookAheadSmoothSpeed}};
    }

    // Toon の陰影設定を JSON データに変換する。
    Json WriteToonArea(const ToonAreaSettings& settings)
    {
        return {{"shadowColor", WriteColor(settings.ShadowColor)},
            {"shadowThreshold", settings.ShadowThreshold}, {"shadowSmoothness", settings.ShadowSmoothness},
            {"minLight", settings.MinLight}};
    }

    // 光源と Toon の設定を一つの JSON データにまとめる。
    Json WriteLighting(const AreaLightingSettings& settings)
    {
        const Vector4& direction = settings.Directional.Direction;
        return {{"directional", {{"ambient", WriteColor(settings.Directional.Ambient)},
            {"diffuse", WriteColor(settings.Directional.Diffuse)},
            {"direction", Json::array({direction.x, direction.y, direction.z})}}},
            {"toon", {{"body", WriteToonArea(settings.Toon.BodyToon)},
                {"face", WriteToonArea(settings.Toon.FaceToon)}, {"maskThreshold", settings.Toon.MaskThreshold},
                {"maskSmoothness", settings.Toon.MaskSmoothness},
                {"showAreaMask", settings.Toon.ShowAreaMask != 0.0f}}}};
    }
}

// 物件・Area・各設定をまとめて、ステージ全体の JSON データを作る。
nlohmann::json SceneDefinitionWriter::Encode(const SceneDefinition& definition)
{
    Json objects = Json::array();
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        objects.push_back({{"id", object.Id}, {"type", ObjectTypeName(object.Type)}, {"active", object.Active},
            {"transform", {{"position", Vector(object.InitialTransform.GetPosition())},
                {"rotationDegrees", Vector(object.InitialTransform.GetRotation() * (180.0f / DirectX::XM_PI))},
                {"scale", Vector(object.InitialTransform.GetScale())}}},
            {"properties", {{"size", Vector(object.Size)}, {"radius", object.Radius},
                {"bottomLength", object.BottomLength}, {"topLength", object.TopLength},
                {"topPosition", object.TopPosition}}}});
        if (object.Appearance)
        {
            const SceneObjectAppearanceSettings& appearance = *object.Appearance;
            const OutlineSettings& outline = appearance.Outline;
            objects.back()["appearance"] = {{"tint", WriteColor(appearance.Tint)},
                {"outline", {{"enabled", outline.Enabled}, {"color", WriteColor(outline.Color)},
                    {"nearDistance", outline.NearDistance}, {"farDistance", outline.FarDistance},
                    {"nearExpansion", outline.NearExpansion}, {"farExpansion", outline.FarExpansion}}}};
        }
    }
    Json cameras = Json::object();
    for (const auto& [id, settings] : definition.CameraProfiles) cameras[id] = WriteCamera(settings);
    Json lighting = Json::object();
    for (const auto& [id, settings] : definition.LightingProfiles) lighting[id] = WriteLighting(settings);
    Json areas = Json::array();
    for (const StageAreaDefinition& area : definition.StageAreas)
        areas.push_back({{"id", area.Id}, {"priority", area.Priority},
            {"bounds", {{"min", Vector(area.Bounds.Min)}, {"max", Vector(area.Bounds.Max)}}},
            {"cameraProfileId", area.CameraProfileId}, {"lightingProfileId", area.LightingProfileId},
            {"movementSettings", WriteMovement(area.MovementSettings)}});
    return {{"formatVersion", 1}, {"name", definition.Name}, {"playerId", definition.PlayerId},
        {"objects", std::move(objects)}, {"defaultMovementSettings", WriteMovement(definition.DefaultMovementSettings)},
        {"camera", {{"position", Vector(definition.CameraPosition)}, {"target", Vector(definition.CameraTarget)},
            {"nearPlane", definition.NearPlane}, {"farPlane", definition.FarPlane},
            {"defaultProfileId", definition.DefaultCameraProfileId}, {"profiles", std::move(cameras)}}},
        {"lighting", {{"defaultProfileId", definition.DefaultLightingProfileId}, {"profiles", std::move(lighting)}}},
        {"stageAreas", std::move(areas)}};
}

// 配置と既存ファイルを検証し、JsonFile でファイルへ書き込む。
bool SceneDefinitionWriter::Save(const std::string& filePath, const SceneDefinition& definition, std::string& error)
{
    try
    {
        const Json document = Encode(definition);
        SceneDefinition checked;
        if (!SceneDefinitionLoader::Decode(document, checked, error)) return false;
        std::string resolved;
        if (!ResourceManager::ResolvePath(filePath, resolved, error)) return false;
        const auto path = std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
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
