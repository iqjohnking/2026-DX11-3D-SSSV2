#pragma once

#include <map>
#include <optional>
#include "OutlineSettings.h"
#include <string>
#include <vector>
#include "AreaMovementSettings.h"
#include "AreaCameraSettings.h"
#include "AreaLightingSettings.h"
#include "CollisionGeometry.h"
#include "Transform.h"

enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot };

// 保存する外観だけを持つ。被弾 Flash や GPU 資源は含めない。
struct SceneObjectAppearanceSettings
{
    DirectX::SimpleMath::Color Tint{1.0f, 1.0f, 1.0f, 1.0f};
    OutlineSettings Outline;
    bool operator==(const SceneObjectAppearanceSettings& other) const
    {
        return Tint == other.Tint && Outline.Enabled == other.Outline.Enabled && Outline.Color == other.Outline.Color &&
            Outline.NearDistance == other.Outline.NearDistance && Outline.FarDistance == other.Outline.FarDistance &&
            Outline.NearExpansion == other.Outline.NearExpansion && Outline.FarExpansion == other.Outline.FarExpansion;
    }
};

// ステージに作る物件の種類、初期配置、寸法、外観を保持する。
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
    // 省略時は具体物件の調整済み初期値を使う。
    std::optional<SceneObjectAppearanceSettings> Appearance;
};

// Area の範囲と優先順位、使用するカメラ・光源・移動設定を保持する。
struct StageAreaDefinition
{
    std::string Id;
    BoundingBoxAABB Bounds{};
    int Priority = 0;
    std::string CameraProfileId;
    std::string LightingProfileId;
    AreaMovementSettings MovementSettings;
};

// ゲームの読み込みとエディターが共用する、ステージ全体の配置データ。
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
