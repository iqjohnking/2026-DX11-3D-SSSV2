#pragma once

#include <map>
#include <string>
#include <vector>
#include "AreaMovementSettings.h"
#include "AreaCameraSettings.h"
#include "AreaLightingSettings.h"
#include "CollisionGeometry.h"
#include "Transform.h"

enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot };

struct SceneObjectDefinition
{
    std::string Id;
    SceneObjectType Type = SceneObjectType::StageGround;
    Transform InitialTransform;
    bool Active = true;
    // 寸法と Transform の拡大率は別の配置データとして保持する。
    DirectX::SimpleMath::Vector3 Size{1.0f, 1.0f, 1.0f};
    float Radius = 1.0f;
    float BottomLength = 1.0f;
    float TopLength = 1.0f;
    float TopPosition = 1.0f;
};

struct StageAreaDefinition
{
    std::string Id;
    BoundingBoxAABB Bounds{};
    int Priority = 0;
    std::string CameraProfileId;
    std::string LightingProfileId;
    AreaMovementSettings MovementSettings;
};

struct SceneDefinition
{
    std::string Name;
    std::string PlayerId;
    std::vector<SceneObjectDefinition> Objects;
    std::vector<StageAreaDefinition> StageAreas;
    AreaMovementSettings DefaultMovementSettings;
    std::string DefaultCameraProfileId = "default";
    std::string DefaultLightingProfileId = "default";
    std::map<std::string, AreaCameraSettings> CameraProfiles;
    std::map<std::string, AreaLightingSettings> LightingProfiles;
    DirectX::SimpleMath::Vector3 CameraPosition{4.0f, 2.3f, -7.0f};
    DirectX::SimpleMath::Vector3 CameraTarget{0.0f, 0.9f, -3.0f};
    float NearPlane = 0.1f;
    float FarPlane = 1000.0f;
};
