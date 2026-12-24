#include "Scene/Definition/SceneDefinitionApplier.h"

#include <set>

#if defined(_DEBUG)
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#endif
#include "Camera/CameraInteractionState.h"
#include "Camera/CameraManager.h"
#include "Core/Game.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Character/EnemyManager.h"

#include "Object/Character/EnemyManager.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/DoubleJumpCircles.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/OffscreenEnemyIndicator.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/ObjectManager.h"
#include "Object/Terrain/StageBoundaryWall.h"
#include "Object/Terrain/StageBuilding.h"
#include "Object/Terrain/StageCylinder.h"
#include "Object/Terrain/StageGround.h"
#include "Object/Terrain/StagePlatform.h"
#include "Object/Terrain/StageDoor.h"
#include "Object/Terrain/StageRamp.h"
#include "Object/Trigger/GoalObject.h"

#include "Scene/Definition/ObjectOutlineSettingsLoader.h"
#include "Scene/SceneName.h"

namespace
{
    // 場面の表示設定のうち、地形が使う 4 つの効果だけを渡す。
    TerrainEffectToggles TerrainEffects(const StageVisualEffectsSettings& effects)
    {
        return {effects.IsTerrainTextureBlendEnabled, effects.IsTerrainDistanceDetailEnabled,
            effects.IsTerrainSlopeShadeEnabled, effects.IsTerrainColorVariationEnabled};
    }

    // 配置の外観設定を適用するため、対応するオブジェクトの外観を取得する。
    // object は CreateObject が type から作った物体。種類を増やしたら、ここに書くまで警告 C4062 が出る。
    ModelAppearance* Appearance(ObjectBase& object, SceneObjectType type)
    {
        switch (type)
        {
        case SceneObjectType::StageGround:
        case SceneObjectType::StageDoor:
        case SceneObjectType::StagePlatform:
        case SceneObjectType::StageRamp:
        case SceneObjectType::StageCylinder:
            return &static_cast<StageTerrainBase&>(object).GetModelAppearance();
        case SceneObjectType::StageBuilding: return &static_cast<StageBuilding&>(object).GetModelAppearance();
        case SceneObjectType::Lucian: return &static_cast<LucianCharacter&>(object).GetModelAppearance();
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
        case SceneObjectType::EnemyRobotFlying:
        case SceneObjectType::EnemyRobotBoss:
            return &static_cast<EnemyRobotBase&>(object).GetModelAppearance();
        case SceneObjectType::Goal:
        case SceneObjectType::Checkpoint: return &static_cast<GoalObject&>(object).GetModelAppearance();
        }
        return nullptr;
    }

    // 遮蔽淡化の見た目の分類。主役と Goal は遮蔽に参加しない（AllowsCameraQueries）ので地形扱いのままでよい。
    CameraOcclusionGroup GetOcclusionGroup(SceneObjectType type)
    {
        switch (type)
        {
        case SceneObjectType::StageGround: return CameraOcclusionGroup::Ground;
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
        case SceneObjectType::EnemyRobotFlying:
        case SceneObjectType::EnemyRobotBoss: return CameraOcclusionGroup::Enemy;
        default: return CameraOcclusionGroup::Terrain;
        }
    }

    // カメラと関わる物体だけが状態を持つ。持たない物体には何もしない。
    void ApplyCameraInteraction(ObjectBase& object, const SceneObjectDefinition& definition)
    {
        if (CameraInteractionState* state = object.GetCameraInteractionState())
        {
            state->SetSettings(definition.CameraInteraction);
            state->SetOcclusionGroup(GetOcclusionGroup(definition.Type));
        }
    }

    void ApplyAppearance(ObjectBase& object, SceneObjectType type, const SceneObjectAppearanceSettings& settings)
    {
        if (ModelAppearance* appearance = Appearance(object, type))
        {
            appearance->Parameters.Tint = settings.Tint;
        }
    }

    // オブジェクト本体と、Lucian が持つ剣・ドローンへ class ごとの外輪郭を設定する。
    void ApplyOutline(ObjectBase& object, SceneObjectType type, const ObjectOutlineSettings& outlines)
    {
        if (ModelAppearance* appearance = Appearance(object, type))
        {
            appearance->Outline = outlines.Get(type);
        }
        if (type == SceneObjectType::Lucian)
        {
            static_cast<LucianCharacter&>(object).SetEquipmentOutlines(outlines.LucianSword, outlines.LucianDrone);
        }
    }

#if defined(_DEBUG)
    bool IsSameTransform(const Transform& left, const Transform& right)
    {
        return left.GetPosition() == right.GetPosition() && left.GetScale() == right.GetScale() &&
            (left.GetRotation() - right.GetRotation()).LengthSquared() < 1.0e-10f;
    }

    bool IsSameGeometry(const SceneObjectDefinition& left, const SceneObjectDefinition& right)
    {
        return left.Size == right.Size && left.Radius == right.Radius && left.BottomLength == right.BottomLength &&
            left.TopLength == right.TopLength && left.TopPosition == right.TopPosition && left.PlatformAtlas == right.PlatformAtlas;
    }

    // 種類を増やしたら、寸法を変えられるかどうかをここに書くまで警告 C4062 が出る。
    bool ResizeObject(ObjectBase& object, const SceneObjectDefinition& definition, std::string& error)
    {
        switch (definition.Type)
        {
        case SceneObjectType::Goal:
        case SceneObjectType::Checkpoint: return static_cast<GoalObject&>(object).SetSize(definition.Size, error);
        case SceneObjectType::StageGround:
            return static_cast<StageGround&>(object).SetSize(definition.Size.x, definition.Size.y, definition.Size.z, error);
        case SceneObjectType::StageDoor:
        case SceneObjectType::StagePlatform: return static_cast<StagePlatform&>(object).SetSize(definition.Size, error, definition.PlatformAtlas);
        case SceneObjectType::StageRamp:
            return static_cast<StageRamp&>(object).SetSize(definition.Size.x, definition.Size.y,
                definition.BottomLength, definition.TopLength, definition.TopPosition, error, definition.PlatformAtlas);
        case SceneObjectType::StageCylinder:
            return static_cast<StageCylinder&>(object).SetSize(definition.Radius, definition.Size.y, error, definition.PlatformAtlas);
        // 寸法を持たない種類。
        case SceneObjectType::StageBuilding:
        case SceneObjectType::Lucian:
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
        case SceneObjectType::EnemyRobotFlying:
        case SceneObjectType::EnemyRobotBoss:
            return true;
        }
        return true;
    }
#endif

}

// ===== 準備 =====

bool SceneDefinitionApplier::CreateObjects(Game& game, const SceneDefinition& definition, const std::shared_ptr<const Texture>& groundIndicatorTexture, std::string& error)
{
    if (!definition.ValidateTransformHierarchy(error)) return false;
    Clear();
    m_Definition = definition;
    // 外輪郭の読み込み失敗では場面を止めず、外輪郭なしで続けて報告する。
    std::string outlineMessage;
    if (!ObjectOutlineSettingsLoader::Load(m_Outlines, outlineMessage))
    {
        m_Outlines = ObjectOutlineSettings{};
        OutputDebugStringA((outlineMessage + "\n").c_str());
    }
    // 接地の依存順を守り、追加時も同じ生成関数を使う。
    enum class BuildPhase { Terrain, Player, Actors };
    for (BuildPhase phase : {BuildPhase::Terrain, BuildPhase::Player, BuildPhase::Actors})
    {
        for (const SceneObjectDefinition& object : definition.Objects)
        {
            const bool isAfterPlayer = IsEnemyType(object.Type) || object.Type == SceneObjectType::Goal || object.Type == SceneObjectType::Checkpoint;
            BuildPhase objectPhase = BuildPhase::Terrain;
            if (object.Type == SceneObjectType::Lucian)
            {
                objectPhase = BuildPhase::Player;
            }
            else if (isAfterPlayer)
            {
                objectPhase = BuildPhase::Actors;
            }
            if (objectPhase != phase)
            {
                continue;
            }
            if (!CreateObject(game, definition, object, error))
            {
                error = object.Id + ": " + error;
                return false;
            }
        }
        game.GetObjectManager().ApplyPendingObjects();
    }
    if (!ApplyTransformHierarchy(game.GetObjectManager(), definition, error)) return false;
    UpdateBuriedBuildingColliders();
    if (definition.Boundary)
    {
        game.GetObjectManager().Add(std::make_shared<StageBoundaryWall>(definition.Boundary->Min, definition.Boundary->Max));
        game.GetObjectManager().ApplyPendingObjects();
    }
    // タイトルでは足元の表示を作らない。
    if (groundIndicatorTexture)
    {
        const std::shared_ptr<PlayableCharacterBase> player = GetPlayer();
        std::shared_ptr<PlayerGroundIndicator> indicator = std::make_shared<PlayerGroundIndicator>(player);
        if (!indicator->Initialize(groundIndicatorTexture, error)) return false;

        std::shared_ptr<DoubleJumpCircles> jumpCircles = std::make_shared<DoubleJumpCircles>(player);
        if (!jumpCircles->Initialize(groundIndicatorTexture, error)) return false;

        std::shared_ptr<OffscreenEnemyIndicator> enemyArrows = std::make_shared<OffscreenEnemyIndicator>(player, game.GetEnemies());
        if (!enemyArrows->Initialize(error)) return false;

        game.GetObjectManager().Add(indicator);
        game.GetObjectManager().Add(jumpCircles);
        game.GetObjectManager().Add(enemyArrows);
        game.GetObjectManager().ApplyPendingObjects();
    }
    error.clear();
    return true;
}

bool SceneDefinitionApplier::PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    bool isPlayerLoaded = false;
    bool isMeleeRobotLoaded = false;
    bool isRangedRobotLoaded = false;
    bool isFlyingRobotLoaded = false;
    bool isBossRobotLoaded = false;
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        if (cancelled.load()) return false;

        if (object.Type == SceneObjectType::StageDoor && !StageDoor::PreloadResources(*object.Door, cancelled, error))
        {
            error = "Object " + object.Id + ".properties.door." + error;
            return false;
        }

        if (object.Type == SceneObjectType::Lucian && !isPlayerLoaded)
        {
            if (!LucianCharacter::PreloadResources(cancelled, error)) return false;

            isPlayerLoaded = true;
        }
        if (object.Type == SceneObjectType::EnemyRobot && !isMeleeRobotLoaded)
        {
            if (!EnemyRobotMelee::PreloadResources(cancelled, error)) return false;
            isMeleeRobotLoaded = true;
        }
        if (object.Type == SceneObjectType::EnemyRobotRanged && !isRangedRobotLoaded)
        {
            if (!EnemyRobotBase::PreloadResources(EnemyRobotBase::Variant::Ranged, cancelled, error)) return false;
            isRangedRobotLoaded = true;
        }
        if (object.Type == SceneObjectType::EnemyRobotFlying && !isFlyingRobotLoaded)
        {
            if (!EnemyRobotBase::PreloadResources(EnemyRobotBase::Variant::Flying, cancelled, error)) return false;
            isFlyingRobotLoaded = true;
        }
        if (object.Type == SceneObjectType::EnemyRobotBoss && !isBossRobotLoaded)
        {
            if (!EnemyRobotBoss::PreloadResources(cancelled, error)) return false;
            isBossRobotLoaded = true;
        }
    }
    error.clear();
    return !cancelled.load();
}

#if defined(_DEBUG)
void SceneDefinitionApplier::SetOutlineSettings(const ObjectOutlineSettings& settings)
{
    m_Outlines = settings;
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        if (const std::shared_ptr<ObjectBase> object = FindObject(definition.Id))
        {
            ApplyOutline(*object, definition.Type, m_Outlines);
        }
    }
}

// 途中で失敗した変更を打ち切り、それまでに成功した変更だけを配置に残す。
bool SceneDefinitionApplier::RejectChanges(SceneDefinition& accepted, const std::string& id, std::string& error)
{
    m_Definition = std::move(accepted);
    UpdateBuriedBuildingColliders();
    ++m_ObjectRevision;
    if (!id.empty()) error = id + ": " + error;
    return false;
}

// 編集前後の配置を比較し、追加・削除・変更を現在の世界へ反映する。
bool SceneDefinitionApplier::ApplyChanges(Game& game, const SceneDefinition& definition, bool isSettingsChanged, std::string& error)
{
    // ----- 作り直しが要る変更を断る -----
    if (definition.PlayerId != m_Definition.PlayerId)
    {
        error = "Reload the stage to replace its player.";
        return false;
    }
    // 風向きと風速は即時反映できるが、砂の素材を替えるには発射元の再作成が必要。
    if (definition.SkyboxTexture != m_Definition.SkyboxTexture ||
        definition.Wind.Effect != m_Definition.Wind.Effect || definition.Boundary != m_Definition.Boundary)
    {
        error = "Reload the stage to change skyboxTexture, wind.effect or boundary.";
        return false;
    }
    if (!definition.ValidateTransformHierarchy(error)) return false;
    // 作り直す物体は候補として登録し、親子関係の確定まで古い物体も保持する。
    ObjectManager& objects = game.GetObjectManager();
    const std::size_t pendingStart = objects.GetPendingObjectCount();
    const auto previousBindings = m_Objects;
    SceneDefinition accepted = m_Definition;
    const auto reject = [&](const std::string& id)
    {
        objects.CancelPendingObjectsFrom(pendingStart);
        m_Objects = previousBindings;
        objects.SynchronizeTransforms();
        return RejectChanges(accepted, id, error);
    };
    for (const SceneObjectDefinition& next : definition.Objects)
    {
        const SceneObjectDefinition* previous = m_Definition.FindObject(next.Id);
        if (!previous)
        {
            if (!CreateObject(game, definition, next, error)) return reject(next.Id);
            continue;
        }
        if (!ApplyObjectChange(game, definition, next, *previous, accepted, error)) return reject(next.Id);
    }

    std::vector<std::shared_ptr<ObjectBase>> retired;
    std::vector<ObjectManager::TransformPlacement> placements;
    for (const auto& [id, binding] : previousBindings)
    {
        const std::shared_ptr<ObjectBase> old = binding.Object.lock();
        if (!old || old->IsDestroyRequested()) continue;
        if (!definition.FindObject(id) || old != FindObject(id))
        {
            retired.push_back(old);
            if (old->GetTransformParent())
            {
                placements.push_back({old.get(), nullptr, old->GetWorldTransform(), false});
            }
        }
    }

    // 親を先に並べ、配置変更時の回呼もこの順で実行する。
    struct DoorEdit
    {
        StageDoor* Door;
        Transform Closed;
    };
    std::vector<DoorEdit> doorEdits;
    std::set<std::string> planned;
    const auto planPlacement = [&](auto&& self, const SceneObjectDefinition& next) -> void
    {
        if (!planned.insert(next.Id).second) return;
        if (const SceneObjectDefinition* parentPlacement = definition.FindObject(next.ParentId))
        {
            self(self, *parentPlacement);
        }
        const std::shared_ptr<ObjectBase> object = FindObject(next.Id);
        if (!object) return;
        const std::shared_ptr<ObjectBase> parent = next.ParentId.empty() ? nullptr : FindObject(next.ParentId);
        const std::shared_ptr<const ObjectBase> oldParent = object->GetTransformParent();
        if (!parent && !next.ParentId.empty())
        {
            // プレイ中に親が消えた物体は、今いる場所で独立させる。
            if (oldParent) placements.push_back({object.get(), nullptr, object->GetWorldTransform(), false});
            return;
        }

        const SceneObjectDefinition* previous = m_Definition.FindObject(next.Id);
        const auto oldBinding = previousBindings.find(next.Id);
        const bool isNew = oldBinding == previousBindings.end() || oldBinding->second.Object.lock() != object;
        const bool hasPlacementChanged = previous && (previous->ParentId != next.ParentId ||
            !IsSameTransform(previous->InitialTransform, next.InitialTransform));
        if (oldParent == parent && (!hasPlacementChanged || isNew)) return;

        if (hasPlacementChanged || isNew || !oldParent)
        {
            Transform local = next.InitialTransform;
            if (auto* door = dynamic_cast<StageDoor*>(object.get()))
            {
                local = door->GetEditedLocalTransform(next.InitialTransform);
                doorEdits.push_back({door, next.InitialTransform});
            }
            placements.push_back({object.get(), parent, local});
            return;
        }
        // 親の描画資源だけを作り直したときは、ゲーム中に動いた子のローカル姿勢を保つ。
        placements.push_back({object.get(), parent, object->GetLocalTransform(), false});
    };
    for (const SceneObjectDefinition& next : definition.Objects)
    {
        planPlacement(planPlacement, next);
    }
    if (!objects.ApplyTransformPlacements(placements, error)) return reject({});
    for (const DoorEdit& edit : doorEdits)
    {
        edit.Door->SetClosedTransform(edit.Closed);
    }
    for (const std::shared_ptr<ObjectBase>& old : retired)
    {
        if (EnemyRobotBase* enemy = dynamic_cast<EnemyRobotBase*>(old.get()))
        {
            game.GetEnemies().Remove(*enemy);
        }
        else
        {
            objects.Remove(*old);
        }
    }
    for (const SceneObjectDefinition& previous : m_Definition.Objects)
    {
        if (!definition.FindObject(previous.Id)) m_Objects.erase(previous.Id);
    }
    objects.SynchronizeTransforms();
    // ----- カメラ -----
    if (definition.CameraPosition != m_Definition.CameraPosition || definition.CameraTarget != m_Definition.CameraTarget)
    {
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            cameras->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
        }
    }
    // ----- 地形の効果 -----
    const TerrainEffectToggles effects = TerrainEffects(definition.VisualEffects);
    if (effects != TerrainEffects(m_Definition.VisualEffects))
    {
        for (const SceneObjectDefinition& ground : definition.Objects)
        {
            if (ground.TerrainBlend)
            {
                if (const std::shared_ptr<ObjectBase> object = FindObject(ground.Id))
                {
                    static_cast<StageTerrainBase&>(*object).SetVisualEffects(*ground.TerrainBlend, effects);
                }
            }
        }
    }
    // ----- 建物の砂ぼこり -----
    const BuildingDustSettings& dust = definition.VisualEffects.BuildingDust;
    if (dust != m_Definition.VisualEffects.BuildingDust)
    {
        for (const SceneObjectDefinition& target : definition.Objects)
        {
            const std::shared_ptr<ObjectBase> object = FindObject(target.Id);
            if (!object) continue;
            if (target.Type == SceneObjectType::StageBuilding)
            {
                static_cast<StageBuilding&>(*object).SetDustSettings(dust);
            }
            else if (target.PlatformAtlas)
            {
                static_cast<StageTerrainBase&>(*object).SetDustSettings(dust);
            }
        }
    }
    // ----- 確定 -----
    m_Definition = definition;
    // 地面の寸法や有無の変更でも結果が変わるため、動かした建物だけでなく全ての建物を判定し直す。
    UpdateBuriedBuildingColliders();
    ++m_ObjectRevision;
    if (isSettingsChanged)
    {
        ++m_SettingsRevision;
    }
    error.clear();
    return true;
}
#endif

bool SceneDefinitionApplier::RespawnEnemy(Game& game, const std::string& id, std::string& error)
{
    const SceneObjectDefinition* definition = m_Definition.FindObject(id);
    if (!definition || !IsEnemyType(definition->Type))
    {
        error = id + ": enemy placement was not found.";
        return false;
    }
    return CreateObject(game, m_Definition, *definition, error);
}

// ===== 終了 =====

void SceneDefinitionApplier::Clear()
{
    m_Objects.clear();
    m_Definition = {};
#if defined(_DEBUG)
    ++m_SettingsRevision;
#endif
}

// ===== 細部 =====

std::shared_ptr<ObjectBase> SceneDefinitionApplier::FindObject(const std::string& id) const
{
    const std::map<std::string, Binding>::const_iterator found = m_Objects.find(id);
    if (found == m_Objects.end()) return nullptr;

    std::shared_ptr<ObjectBase> object = found->second.Object.lock();
    if (object && !object->IsDestroyRequested())
    {
        return object;
    }
    return nullptr;
}

#if defined(_DEBUG)
const SceneObjectAppearanceSettings* SceneDefinitionApplier::GetDefaultAppearance(const std::string& id) const
{
    const std::map<std::string, Binding>::const_iterator found = m_Objects.find(id);
    if (found != m_Objects.end())
    {
        return &found->second.DefaultAppearance;
    }
    return nullptr;
}

// 既存オブジェクト一つ分の変更を反映し、受け付けた内容を accepted に書く。断る変更では error を設定して false を返す。
bool SceneDefinitionApplier::ApplyObjectChange(Game& game, const SceneDefinition& definition, const SceneObjectDefinition& next,
    const SceneObjectDefinition& previous, SceneDefinition& accepted, std::string& error)
{
    const bool isPlatformToDoor = previous.Type == SceneObjectType::StagePlatform && next.Type == SceneObjectType::StageDoor;
    if ((!isPlatformToDoor && next.Type != previous.Type) || next.BuildingIndex != previous.BuildingIndex ||
        next.Heightmap != previous.Heightmap)
    {
        error = "An existing object cannot change type.";
        return false;
    }
    if (next.DiffuseTexture != previous.DiffuseTexture)
    {
        error = "Reload the stage to change an existing ground's diffuseTexture.";
        return false;
    }
    if (next.TerrainBlend != previous.TerrainBlend)
    {
        error = "Reload the stage to change terrainBlend.";
        return false;
    }
    std::shared_ptr<ObjectBase> object = FindObject(next.Id);
    // 遊びで消えた敵を、関係のない設定変更で復活させない。
    if (!object)
    {
        return true;
    }
    const bool isBuildingCollisionChanged = next.Type == SceneObjectType::StageBuilding &&
        next.IsCollisionEnabled != previous.IsCollisionEnabled;
    if (isPlatformToDoor || next.Door != previous.Door || next.IsCollisionOnly != previous.IsCollisionOnly ||
        next.PlatformAtlas.has_value() != previous.PlatformAtlas.has_value() || isBuildingCollisionChanged)
    {
        // 描画資源や建物の衝突形状が変わる場合は作り直す。失敗時は元の物体を残す。
        if (!CreateObject(game, definition, next, error)) return false;
        if (!isPlatformToDoor && next.Type == SceneObjectType::StageDoor && static_cast<StageDoor&>(*object).HasStartedOpening())
        {
            if (const std::shared_ptr<StageDoor> door = std::dynamic_pointer_cast<StageDoor>(FindObject(next.Id)))
            {
                door->FinishOpening();
            }
        }
        return true;
    }
    if (!IsSameGeometry(next, previous) && !ResizeObject(*object, next, error))
    {
        return false;
    }
    if (IsTerrainType(next.Type) && next.IsCollisionEnabled != previous.IsCollisionEnabled)
    {
        static_cast<StageTerrainBase&>(*object).SetCollisionEnabled(next.IsCollisionEnabled);
    }
    if (next.IsActive != previous.IsActive || next.IsSummoned != previous.IsSummoned)
    {
        object->SetActive(next.IsActive && !next.IsSummoned);
    }
    if (next.CameraInteraction != previous.CameraInteraction)
    {
        ApplyCameraInteraction(*object, next);
    }
    if (next.Appearance != previous.Appearance)
    {
        const SceneObjectAppearanceSettings& appearance = (next.Appearance) ? *next.Appearance : m_Objects.at(next.Id).DefaultAppearance;
        ApplyAppearance(*object, next.Type, appearance);
    }
    if (SceneObjectDefinition* saved = accepted.FindObject(next.Id))
    {
        *saved = next;
        saved->ParentId = previous.ParentId;
        saved->InitialTransform = previous.InitialTransform;
    }
    return true;
}
#endif

std::shared_ptr<PlayableCharacterBase> SceneDefinitionApplier::GetPlayer() const
{
    return std::dynamic_pointer_cast<PlayableCharacterBase>(FindObject(m_Definition.PlayerId));
}

void SceneDefinitionApplier::UpdateBuriedBuildingColliders()
{
    std::vector<HeightfieldCollider> grounds;
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        if (definition.Type != SceneObjectType::StageGround) continue;
        const std::shared_ptr<ObjectBase> ground = FindObject(definition.Id);
        if (!ground || !ground->IsActive()) continue;
        for (const Collider& collider : ground->GetColliders())
        {
            if (collider.IsEnabled && collider.shape == ColliderShape::Heightfield)
            {
                grounds.push_back(collider.heightfield);
            }
        }
    }
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        if (definition.Type != SceneObjectType::StageBuilding) continue;
        if (const std::shared_ptr<ObjectBase> building = FindObject(definition.Id))
        {
            static_cast<StageBuilding&>(*building).UpdateBuriedColliders(grounds);
        }
    }
}

bool SceneDefinitionApplier::ApplyTransformHierarchy(ObjectManager& objects, const SceneDefinition& definition, std::string& error)
{
    // 登録順は変えず、親の姿勢だけ先に確定する。
    std::set<std::string> applied;
    const auto apply = [&](auto&& self, const SceneObjectDefinition& placement) -> bool
    {
        if (applied.contains(placement.Id)) return true;
        const SceneObjectDefinition* parentPlacement = placement.ParentId.empty() ? nullptr : definition.FindObject(placement.ParentId);
        if (parentPlacement && !self(self, *parentPlacement)) return false;
        const std::shared_ptr<ObjectBase> child = FindObject(placement.Id);
        const std::shared_ptr<ObjectBase> parent = parentPlacement ? FindObject(parentPlacement->Id) : nullptr;
        if (child && child->GetTransformParent() != parent)
        {
            if (!objects.SetTransformParent(*child, parent, ObjectManager::ReparentMode::KeepWorld))
            {
                error = "Object " + placement.Id + ": could not apply parentId.";
                return false;
            }
            if (parent || placement.ParentId.empty())
            {
                if (StageDoor* door = dynamic_cast<StageDoor*>(child.get()))
                {
                    door->SetClosedTransform(placement.InitialTransform);
                }
                else if (!child->SetLocalTransform(placement.InitialTransform))
                {
                    error = "Object " + placement.Id + ": could not apply local transform.";
                    return false;
                }
            }
        }
        applied.insert(placement.Id);
        return true;
    };
    for (const SceneObjectDefinition& placement : definition.Objects)
    {
        if (!apply(apply, placement)) return false;
    }
    return true;
}

// オブジェクトの種類に応じて生成・初期化し、配置された外観と有効状態を設定する。
bool SceneDefinitionApplier::CreateObject(Game& game, const SceneDefinition& scene, const SceneObjectDefinition& definition, std::string& error)
{
    ObjectManager& objects = game.GetObjectManager();
    std::shared_ptr<ObjectBase> object;
    std::shared_ptr<StageTerrainBase> terrain;
    const Transform initialWorld = scene.GetObjectWorldTransform(definition);
    switch (definition.Type)
    {
    case SceneObjectType::StageGround:
    {
        std::shared_ptr<StageGround> ground = std::make_shared<StageGround>(definition.Heightmap);
        bool hasSharedHeightfield = false;
        if (!definition.Heightmap.empty())
        {
            // 先に作った同じ地形から形状を共有する。位置と外観は個別に持つ。
            for (const SceneObjectDefinition& candidate : m_Definition.Objects)
            {
                if (candidate.Type != SceneObjectType::StageGround || candidate.Heightmap != definition.Heightmap ||
                    candidate.DiffuseTexture != definition.DiffuseTexture)
                {
                    continue;
                }
                const std::shared_ptr<ObjectBase> existing = FindObject(candidate.Id);
                if (existing && ground->ShareHeightfieldFrom(static_cast<const StageGround&>(*existing), definition.Size))
                {
                    hasSharedHeightfield = true;
                    break;
                }
            }
        }
        if (!hasSharedHeightfield && !ground->SetSize(definition.Size.x, definition.Size.y, definition.Size.z, error))
        {
            error = "Object " + definition.Id + ": " + error;
            return false;
        }
        terrain = ground;
        break;
    }
    case SceneObjectType::StageDoor:
    {
        const std::shared_ptr<StageDoor> door = std::make_shared<StageDoor>(definition.Size.x, definition.Size.y,
            definition.Size.z, definition.PlatformAtlas);
        if (!door->InitializeDoor(*definition.Door, initialWorld, error))
        {
            error = "Object " + definition.Id + ".properties.door." + error;
            return false;
        }
        terrain = door;
        break;
    }
    case SceneObjectType::StagePlatform:
        terrain = std::make_shared<StagePlatform>(definition.Size.x, definition.Size.y, definition.Size.z, definition.PlatformAtlas);
        break;
    case SceneObjectType::StageRamp:
        terrain = std::make_shared<StageRamp>(definition.Size.x, definition.Size.y,
            definition.BottomLength, definition.TopLength, definition.TopPosition, definition.PlatformAtlas);
        break;
    case SceneObjectType::StageCylinder: terrain = std::make_shared<StageCylinder>(definition.Radius, definition.Size.y, definition.PlatformAtlas); break;
    case SceneObjectType::StageBuilding:
    {
        std::shared_ptr<StageBuilding> building = std::make_shared<StageBuilding>(definition.BuildingIndex);
        ApplyCameraInteraction(*building, definition);
        building->SetWorldTransform(initialWorld);
        if (!building->Initialize(error, definition.IsCollisionEnabled)) return false;
        building->SetDustSettings(m_Definition.VisualEffects.BuildingDust);
        object = building;
        break;
    }
    case SceneObjectType::Goal:
    case SceneObjectType::Checkpoint:
    {
        std::shared_ptr<GoalObject> goal = std::make_shared<GoalObject>(definition.Size, GetPlayer(), definition.Type == SceneObjectType::Goal);
        ApplyCameraInteraction(*goal, definition);
        goal->SetWorldTransform(initialWorld);
        if (!goal->Initialize(error)) return false;

        object = goal;
        break;
    }
    case SceneObjectType::Lucian:
    {
        std::shared_ptr<LucianCharacter> player = std::make_shared<LucianCharacter>(game.GetBullets(), game.GetEnemies());
        ApplyCameraInteraction(*player, definition);
        player->SetWorldTransform(initialWorld);
        if (!player->Initialize(error)) return false;

        object = player;
        break;
    }
    case SceneObjectType::EnemyRobot:
    case SceneObjectType::EnemyRobotRanged:
    case SceneObjectType::EnemyRobotFlying:
    case SceneObjectType::EnemyRobotBoss:
    {
        const EnemyRobotBase::Variant variant = (definition.Type == SceneObjectType::EnemyRobot) ? EnemyRobotBase::Variant::Melee :
            (definition.Type == SceneObjectType::EnemyRobotFlying) ? EnemyRobotBase::Variant::Flying :
            (definition.Type == SceneObjectType::EnemyRobotBoss) ? EnemyRobotBase::Variant::Boss : EnemyRobotBase::Variant::Ranged;
        // 敵の生成と世界への追加は EnemyManager が行う。
        const std::shared_ptr<EnemyRobotBase> enemy = game.GetEnemies().Spawn(definition.Id, variant, GetPlayer(), initialWorld, error);
        if (!enemy) return false;

        ApplyCameraInteraction(*enemy, definition);
        object = enemy;
        break;
    }
    }
    if (terrain)
    {
        ApplyCameraInteraction(*terrain, definition);
        terrain->SetCollisionEnabled(definition.IsCollisionEnabled);
        terrain->SetWorldTransform(initialWorld);
        const TerrainBlendSettings* blend = definition.TerrainBlend.has_value() ? &*definition.TerrainBlend : nullptr;
        const bool hasAtlas = definition.PlatformAtlas.has_value();
        const std::string texturePath = hasAtlas ? PlatformAtlasSettings::kTexturePath : definition.DiffuseTexture;
        // 当たり判定だけの足場は SetTransform で OBB を更新し、描画資源は作らない。
        if (!definition.IsCollisionOnly && !terrain->Initialize(error, texturePath, blend, TerrainEffects(m_Definition.VisualEffects), hasAtlas))
        {
            error = "Object " + definition.Id + ": " + error;
            return false;
        }
        terrain->SetDustSettings(m_Definition.VisualEffects.BuildingDust);

        object = terrain;
    }
    if (!object)
    {
        error = "Unsupported stage object type.";
        return false;
    }
    Binding binding;
    binding.Object = object;
#if defined(_DEBUG)
    if (const ModelAppearance* appearance = Appearance(*object, definition.Type))
    {
        binding.DefaultAppearance.Tint = appearance->Parameters.Tint;
    }
#endif
    ApplyOutline(*object, definition.Type, m_Outlines);
    if (definition.Appearance)
    {
        ApplyAppearance(*object, definition.Type, *definition.Appearance);
    }
    // 召喚待ちの敵は生成だけしておき、機関が呼ぶまで隠す。
    object->SetActive(definition.IsActive && !definition.IsSummoned);
    if (!IsEnemyType(definition.Type))
    {
        objects.Add(object);
    }
    m_Objects[definition.Id] = std::move(binding);
    return true;
}
