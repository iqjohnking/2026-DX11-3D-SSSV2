#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "Scene/Stage/Area/AreaSettings.h"
#include "Scene/Stage/StageWeather.h"
#include "Camera/AreaCameraSettings.h"
#include "Collision/CollisionGeometry.h"
#include "Camera/CameraInteractionSettings.h"
#include "Graphics/Passes/PostProcess/FogSettings.h"
#include "Graphics/Model/PlatformAtlasSettings.h"
#include "Object/Terrain/BuildingDustSettings.h"
#include "Object/Transform.h"
#include "Object/Terrain/TerrainBlendSettings.h"
#include "Scene/Definition/SceneObjectType.h"

/// オブジェクトごとに保存する外観だけを持つ。外輪郭は種類ごとの共通設定（rendering.json）に置く。
/// 被弾 Flash や GPU 資源は含めない。
struct SceneObjectAppearanceSettings
{
    DirectX::SimpleMath::Color Tint{1.0f, 1.0f, 1.0f, 1.0f};
    bool operator==(const SceneObjectAppearanceSettings& other) const { return Tint == other.Tint; }
};

/// 閉じた姿勢を基準にした扉の落下、揺れと煙の設定。
struct StageDoorDefinition
{
    float OpenSeconds = 0.0f;
    float DropDistance = 0.0f;
    float ShakeDistance = 0.0f;
    float ShakeFrequency = 0.0f;
    std::string SmokeEffect;
    std::vector<DirectX::SimpleMath::Vector3> SmokePositions;
    bool operator==(const StageDoorDefinition&) const = default;
};

/// ステージに作るオブジェクトの種類、初期配置、寸法、外観を保持する。
struct SceneObjectDefinition
{
    std::string Id;
    SceneObjectType Type = SceneObjectType::StageGround;
    std::string ParentId;
    /// 親がある場合は親に対する初期姿勢。親がなければワールド姿勢。
    Transform InitialTransform;
    bool IsActive = true;
    /// 敵だけ。開始時は隠れて動かず、機関の召喚で初めて現れる。
    bool IsSummoned = false;
    bool IsCollisionEnabled = true;
    CameraInteractionSettings CameraInteraction{false, false, false, false};
    /// 寸法と Transform の拡大率は別の配置データとして保持する。
    DirectX::SimpleMath::Vector3 Size{1.0f, 1.0f, 1.0f};
    int BuildingIndex = 1;
    std::optional<PlatformAtlasSettings> PlatformAtlas;
    bool IsCollisionOnly = false;
    std::optional<StageDoorDefinition> Door;
    /// StageGround の高さマップのパス。空なら平らな地面。
    std::string Heightmap;
    /// StageGround の色テクスチャ。未指定なら既定の格子模様を使う。
    std::string DiffuseTexture;
    std::optional<TerrainBlendSettings> TerrainBlend;
    float Radius = 1.0f;
    float BottomLength = 1.0f;
    float TopLength = 1.0f;
    float TopPosition = 1.0f;
    /// 省略時は具体オブジェクトの調整済み初期値を使う。
    std::optional<SceneObjectAppearanceSettings> Appearance;
};

/// Area の範囲と優先順位、使用するカメラ・光源・移動設定を保持する。
struct StageAreaDefinition
{
    std::string Id;
    BoundingBoxAABB Bounds{};
    int Priority = 0;
    std::string RailPathId;
    std::string CameraProfileId;
    std::string LightingProfileId;
    /// 未指定ならステージの天気を使う。None ならこの区画では天気の効果を止める。
    std::optional<StageWeather> Weather;
    /// 区画に入るときに光源と霧などを切り替える秒数。未指定ならステージの LightingBlendSeconds。
    std::optional<float> LightingBlendSeconds;
    /// この区画の浮遊型の敵が保つ、真下の地形からの高さ。未指定なら敵の設定（hoverHeightAboveGround）。
    std::optional<float> FlyingEnemyHeight;
    AreaMovementSettings MovementSettings;
};

/// 条件（撃破・検査点への到達）を満たしたときに一度だけ、扉を開く・演出を予約する・敵を召喚する。
struct StageMechanismDefinition
{
    enum class Condition { DefeatCount, DefeatEnemies, ReachCheckpoint };
    enum class Action { OpenDoor, PlayCutscene, SummonEnemies, Victory };

    std::string Id;
    Condition ConditionType = Condition::DefeatCount;
    int EnemyCount = 0;
    std::vector<std::string> EnemyIds;
    /// ReachCheckpoint の検査点。
    std::string CheckpointId;
    Action ActionType = Action::OpenDoor;
    /// OpenDoor の扉、PlayCutscene の演出。
    std::string TargetId;
    /// SummonEnemies で現れる、召喚待ちの敵。
    std::vector<std::string> SummonIds;
    bool operator==(const StageMechanismDefinition&) const = default;
};

/// ステージ共通の風。各倍率は横方向の流れにだけ使う。
struct StageWindSettings
{
    /// 風が進む向き。XZ 平面で +X から +Z へ測った角度。
    float DirectionDegrees = 0.0f;
    float Speed = 0.0f;
    float DustNoiseInfluence = 1.0f;
    float SandInfluence = 1.0f;
    float RainInfluence = 1.0f;
    float SnowInfluence = 1.0f;
    /// assets/settings/particles.json の循環エフェクト名。
    std::string Effect;
    bool operator==(const StageWindSettings&) const = default;
};

/// 見えない壁で囲む XZ の範囲。Vector2 の y はワールドの Z。壁は周囲の地形を変更しない。
struct StageBoundarySettings
{
    DirectX::SimpleMath::Vector2 Min;
    DirectX::SimpleMath::Vector2 Max;
    bool operator==(const StageBoundarySettings&) const = default;
};

/// 動作を試す関卡の設定。敵は行動せず、倒されると配置した場所へ新しく現れる。
struct StageTrainingSettings
{
    /// 敵が消えてから、次の敵が現れるまでの秒数。
    float RespawnSeconds = 0.0f;
    bool operator==(const StageTrainingSettings&) const = default;
};

/// ステージの表示効果を種類ごとに切り替える。省略時は有効で、描画に必要な素材や設定がある場合に使う。
struct StageVisualEffectsSettings
{
    bool IsSkyboxEnabled = true;
    bool IsDistanceFogEnabled = true;
    bool IsHeightFogEnabled = true;
    bool IsDustNoiseEnabled = true;
    bool IsWindParticlesEnabled = true;
    bool IsFootprintsEnabled = true;
    bool IsTerrainTextureBlendEnabled = true;
    bool IsTerrainDistanceDetailEnabled = true;
    bool IsTerrainSlopeShadeEnabled = true;
    bool IsTerrainColorVariationEnabled = true;
    BuildingDustSettings BuildingDust;
    bool operator==(const StageVisualEffectsSettings&) const = default;
};

/// ゲームとエディターで共用する、関卡の初期配置、区画、演出、見た目の設定。
struct SceneDefinition
{
    std::string Name;
    std::string PlayerId;
    /// リニア色。距離霧の色と HDR 背景で共用する。
    std::optional<DirectX::SimpleMath::Color> BackgroundColor;
    std::string SkyboxTexture;
    StageVisualEffectsSettings VisualEffects;
    /// 距離霧はステージの背景色を使う。
    FogSettings Fog;
    StageWeather DefaultWeather = StageWeather::None;
    StageWindSettings Wind;
    std::optional<StageBoundarySettings> Boundary;
    /// 指定した関卡は訓練場になる。未指定なら通常の関卡。
    std::optional<StageTrainingSettings> Training;
    std::vector<SceneObjectDefinition> Objects;
    std::vector<StageAreaDefinition> StageAreas;
    std::vector<StageMechanismDefinition> Mechanisms;
    std::map<std::string, std::vector<DirectX::SimpleMath::Vector3>> RailPaths;
    AreaMovementSettings DefaultMovementSettings;
    std::string DefaultCameraProfileId = "default";
    std::string DefaultLightingProfileId = "default";
    std::map<std::string, AreaCameraSettings> CameraProfiles;
    std::map<std::string, AreaLightingSettings> LightingProfiles;
    /// Area を切り替える時の光源・霧の漸変秒数。0 は即時。
    float LightingBlendSeconds = 0.0f;
    DirectX::SimpleMath::Vector3 CameraPosition{4.0f, 2.3f, -7.0f};
    DirectX::SimpleMath::Vector3 CameraTarget{0.0f, 0.9f, -3.0f};
    float NearPlane = 0.1f;
    float FarPlane = 1000.0f;

    /// Id でオブジェクトを探す。見つからなければ nullptr。
    SceneObjectDefinition* FindObject(const std::string& id)
    {
        for (SceneObjectDefinition& object : Objects)
        {
            if (object.Id == id) return &object;
        }

        return nullptr;
    }
    /// Id でオブジェクトを探す。見つからなければ nullptr。
    const SceneObjectDefinition* FindObject(const std::string& id) const
    {
        for (const SceneObjectDefinition& object : Objects)
        {
            if (object.Id == id) return &object;
        }

        return nullptr;
    }
    /// Id で Area を探す。見つからなければ nullptr。
    StageAreaDefinition* FindArea(const std::string& id)
    {
        for (StageAreaDefinition& area : StageAreas)
        {
            if (area.Id == id) return &area;
        }

        return nullptr;
    }
    /// Id で Area を探す。見つからなければ nullptr。
    const StageAreaDefinition* FindArea(const std::string& id) const
    {
        for (const StageAreaDefinition& area : StageAreas)
        {
            if (area.Id == id) return &area;
        }

        return nullptr;
    }
    /// 指定した光源設定をコピーし、未指定の霧と砂の模様をステージ既定値で補う。profileId は登録済みの ID を渡す。
    AreaLightingSettings GetResolvedLighting(const std::string& profileId) const
    {
        AreaLightingSettings lighting = LightingProfiles.at(profileId);
        if (!lighting.Fog.Distance)
        {
            lighting.Fog.Distance = Fog.Distance;
        }
        if (!lighting.Fog.HeightFog)
        {
            lighting.Fog.HeightFog = Fog.HeightFog;
        }
        if (!lighting.Fog.DustNoise)
        {
            lighting.Fog.DustNoise = Fog.DustNoise;
        }
        return lighting;
    }
    // 配置の親子関係をたどってワールド姿勢を求める。
    Transform GetObjectWorldTransform(const SceneObjectDefinition& object) const
    {
        if (const SceneObjectDefinition* parent = FindObject(object.ParentId))
        {
            return Transform::Compose(object.InitialTransform, GetObjectWorldTransform(*parent));
        }
        return object.InitialTransform;
    }

    void SetObjectWorldPosition(SceneObjectDefinition& object, const DirectX::SimpleMath::Vector3& position) const
    {
        if (const SceneObjectDefinition* parent = FindObject(object.ParentId))
        {
            object.InitialTransform.SetPosition(Transform::ToLocalPosition(position, GetObjectWorldTransform(*parent)));
            return;
        }
        object.InitialTransform.SetPosition(position);
    }

    bool ValidateTransformHierarchy(std::string& error) const
    {
        for (const SceneObjectDefinition& object : Objects)
        {
            const SceneObjectDefinition* current = &object;
            std::size_t depth = 0;
            while (!current->ParentId.empty())
            {
                const SceneObjectDefinition* parent = FindObject(current->ParentId);
                if (!parent || parent == &object || ++depth >= Objects.size())
                {
                    error = "Object " + object.Id + ": parentId is missing or cyclic.";
                    return false;
                }
                if (!Transform::CanParent(parent->InitialTransform.GetScale()))
                {
                    error = "Object " + parent->Id + ": a parent requires positive uniform scale.";
                    return false;
                }
                current = parent;
            }
        }
        for (const SceneObjectDefinition& object : Objects)
        {
            if (!object.ParentId.empty() && !AllowsFullRotation(object.Type, !object.Heightmap.empty()))
            {
                if (!Transform::IsUpright(GetObjectWorldTransform(object).GetMatrix()))
                {
                    error = "Object " + object.Id + ": the parent tilts an object that must stay upright.";
                    return false;
                }
            }
        }
        return true;
    }

    // ID に一致した配置を削除した場合は true。
    bool RemoveObject(const std::string& id)
    {
        for (std::vector<SceneObjectDefinition>::iterator it = Objects.begin(); it != Objects.end(); ++it)
        {
            if (it->Id != id)
            {
                continue;
            }
            Objects.erase(it);
            return true;
        }
        return false;
    }
    bool RemoveArea(const std::string& id)
    {
        for (std::vector<StageAreaDefinition>::iterator it = StageAreas.begin(); it != StageAreas.end(); ++it)
        {
            if (it->Id != id)
            {
                continue;
            }
            StageAreas.erase(it);
            return true;
        }
        return false;
    }
};
