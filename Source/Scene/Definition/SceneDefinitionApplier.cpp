#include "Scene/Definition/SceneDefinitionApplier.h"

#if defined(_DEBUG)
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#endif
#include "Camera/CameraInteractionState.h"
#include "Camera/CameraManager.h"
#include "Core/Game.h"

#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/ObjectManager.h"
#include "Object/Terrain/StageBuilding.h"
#include "Object/Terrain/StageCylinder.h"
#include "Object/Terrain/StageGround.h"
#include "Object/Terrain/StagePlatform.h"
#include "Object/Terrain/StageRamp.h"
#include "Object/Trigger/GoalObject.h"

#include "Scene/SceneName.h"

namespace
{
    // 配置の外観設定を適用するため、対応するオブジェクトの外観を取得する。
    ModelAppearance* Appearance(ObjectBase& object)
    {
        if (GoalObject* goal = dynamic_cast<GoalObject*>(&object))
        {
            return &goal->GetModelAppearance();
        }
        if (StageBuilding* building = dynamic_cast<StageBuilding*>(&object))
        {
            return &building->GetModelAppearance();
        }
        if (StageTerrainBase* terrain = dynamic_cast<StageTerrainBase*>(&object))
        {
            return &terrain->GetModelAppearance();
        }
        if (LucianCharacter* player = dynamic_cast<LucianCharacter*>(&object))
        {
            return &player->GetModelAppearance();
        }
        if (EnemyRobotBase* enemy = dynamic_cast<EnemyRobotBase*>(&object))
        {
            return &enemy->GetModelAppearance();
        }
        return nullptr;
    }

    // カメラと関わる物体だけが状態を持つ。持たない物体には何もしない。
    void ApplyCameraInteraction(ObjectBase& object, const CameraInteractionSettings& settings)
    {
        if (CameraInteractionState* state = object.GetCameraInteractionState())
        {
            state->SetSettings(settings);
        }
    }

    // 被弾の通知をカメラの揺れへつなぐ。キャラクター側はカメラを参照しない。
    void ApplyHitShakeListener(CharacterBase& character)
    {
        character.SetHitListener([](const CharacterBase&, const HitInfo& hit)
        {
            if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
            {
                cameras->RequestShake(hit.Attack.Strength);
            }
        });
    }

    void ApplyAppearance(ObjectBase& object, const SceneObjectAppearanceSettings& settings)
    {
        if (ModelAppearance* appearance = Appearance(object))
        {
            appearance->Parameters.Tint = settings.Tint;
        }
    }

    // オブジェクト本体と、Lucian が持つ剣・ドローンへ class ごとの外輪郭を設定する。
    void ApplyOutline(ObjectBase& object, SceneObjectType type, const ObjectOutlineSettings& outlines)
    {
        if (ModelAppearance* appearance = Appearance(object))
        {
            appearance->Outline = outlines.Get(type);
        }
        if (LucianCharacter* player = dynamic_cast<LucianCharacter*>(&object))
        {
            player->SetEquipmentOutlines(outlines.LucianSword, outlines.LucianDrone);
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
            left.TopLength == right.TopLength && left.TopPosition == right.TopPosition;
    }

    bool ResizeObject(ObjectBase& object, const SceneObjectDefinition& definition, std::string& error)
    {
        if (GoalObject* goal = dynamic_cast<GoalObject*>(&object))
        {
            return goal->SetSize(definition.Size, error);
        }
        if (StageGround* ground = dynamic_cast<StageGround*>(&object))
        {
            return ground->SetSize(definition.Size.x, definition.Size.z, error);
        }
        if (StagePlatform* platform = dynamic_cast<StagePlatform*>(&object))
        {
            return platform->SetSize(definition.Size, error);
        }
        if (StageRamp* ramp = dynamic_cast<StageRamp*>(&object))
        {
            return ramp->SetSize(definition.Size.x, definition.Size.y,
            definition.BottomLength, definition.TopLength, definition.TopPosition, error);
        }
        if (StageCylinder* cylinder = dynamic_cast<StageCylinder*>(&object))
        {
            return cylinder->SetSize(definition.Radius, definition.Size.y, error);
        }
        return true;
    }
#endif

}

std::shared_ptr<ObjectBase> SceneDefinitionApplier::FindObject(const std::string& id) const
{
    const std::map<std::string, Binding>::const_iterator found = m_Objects.find(id);
    if (found == m_Objects.end()) return nullptr;

    std::shared_ptr<ObjectBase> object = found->second.Object.lock();
    return (object && !object->IsDestroyRequested()) ? object : nullptr;
}

#if defined(_DEBUG)
const SceneObjectAppearanceSettings* SceneDefinitionApplier::GetDefaultAppearance(const std::string& id) const
{
    const std::map<std::string, Binding>::const_iterator found = m_Objects.find(id);
    return (found != m_Objects.end()) ? &found->second.DefaultAppearance : nullptr;
}
#endif

std::shared_ptr<PlayableCharacterBase> SceneDefinitionApplier::GetPlayer() const
{
    return std::dynamic_pointer_cast<PlayableCharacterBase>(FindObject(m_Definition.PlayerId));
}

void SceneDefinitionApplier::Clear()
{
    m_Objects.clear();
    m_Definition = {};
#if defined(_DEBUG)
    ++m_SettingsRevision;
#endif
}

// オブジェクトの種類に応じて生成・初期化し、配置された外観と有効状態を設定する。
bool SceneDefinitionApplier::CreateObject(Game& game, const SceneObjectDefinition& definition, std::string& error)
{
    ObjectManager& objects = game.GetObjectManager();
    CollisionSystem& collision = game.GetCollisionSystem();
    std::shared_ptr<ObjectBase> object;
    std::shared_ptr<StageTerrainBase> terrain;
    switch (definition.Type)
    {
    case SceneObjectType::StageGround: terrain = std::make_shared<StageGround>(definition.Size.x, definition.Size.z); break;
    case SceneObjectType::StagePlatform: terrain = std::make_shared<StagePlatform>(definition.Size.x, definition.Size.y, definition.Size.z); break;
    case SceneObjectType::StageRamp:
        terrain = std::make_shared<StageRamp>(definition.Size.x, definition.Size.y,
            definition.BottomLength, definition.TopLength, definition.TopPosition);
        break;
    case SceneObjectType::StageCylinder: terrain = std::make_shared<StageCylinder>(definition.Radius, definition.Size.y); break;
    case SceneObjectType::StageBuilding:
    {
        std::shared_ptr<StageBuilding> building = std::make_shared<StageBuilding>(definition.BuildingIndex);
        ApplyCameraInteraction(*building, definition.CameraInteraction);
        building->SetTransform(definition.InitialTransform);
        if (!building->Initialize(error)) return false;
        object = building;
        break;
    }
    case SceneObjectType::Goal:
    {
        std::shared_ptr<GoalObject> goal = std::make_shared<GoalObject>(definition.Size, GetPlayer());
        ApplyCameraInteraction(*goal, definition.CameraInteraction);
        goal->SetTransform(definition.InitialTransform);
        if (!goal->Initialize(error)) return false;

        object = goal;
        break;
    }
    case SceneObjectType::Lucian:
    {
        std::shared_ptr<LucianCharacter> player = std::make_shared<LucianCharacter>(objects, collision);
        ApplyCameraInteraction(*player, definition.CameraInteraction);
        ApplyHitShakeListener(*player);
        player->SetTransform(definition.InitialTransform);
        if (!player->Initialize(error)) return false;

        std::string message;
        LucianRenderingSettings renderingSettings;
        if (RenderingSettingsLoader::LoadLucianSettings(renderingSettings, message))
        {
            player->ApplyRenderingSettings(renderingSettings);
        }
        else
        {
            OutputDebugStringA((message + "\n").c_str());
        }
        object = player;
        break;
    }
    case SceneObjectType::EnemyRobot:
    case SceneObjectType::EnemyRobotRanged:
    {
        std::shared_ptr<EnemyRobotBase> enemy;
        std::shared_ptr<EnemyRobotMelee> melee;
        if (definition.Type == SceneObjectType::EnemyRobot)
        {
            melee = std::make_shared<EnemyRobotMelee>(objects, collision, GetPlayer(), game.GetParticleManager());
            enemy = melee;
        }
        else
        {
            enemy = std::make_shared<EnemyRobotRanged>(objects, collision, GetPlayer(), game.GetParticleManager(), game.GetBulletManager());
        }
        ApplyCameraInteraction(*enemy, definition.CameraInteraction);
        ApplyHitShakeListener(*enemy);
        enemy->SetTransform(definition.InitialTransform);
        if (!enemy->Initialize(error)) return false;
        if (melee && !melee->InitializeGroundWarning(melee, error)) return false;

        object = enemy;
        break;
    }
    }
    if (terrain)
    {
        ApplyCameraInteraction(*terrain, definition.CameraInteraction);
        terrain->SetTransform(definition.InitialTransform);
        if (!terrain->Initialize(error)) return false;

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
    if (const ModelAppearance* appearance = Appearance(*object))
    {
        binding.DefaultAppearance.Tint = appearance->Parameters.Tint;
    }
#endif
    ApplyOutline(*object, definition.Type, m_Outlines);
    if (definition.Appearance)
    {
        ApplyAppearance(*object, *definition.Appearance);
    }
    object->SetActive(definition.IsActive);
    objects.Add(object);
    m_Objects[definition.Id] = std::move(binding);
    return true;
}

bool SceneDefinitionApplier::CreateObjects(Game& game, const SceneDefinition& definition, const std::shared_ptr<const Texture>& groundIndicatorTexture, std::string& error)
{
    Clear();
    m_Definition = definition;
    // 外輪郭の読み込み失敗では場面を止めず、外輪郭なしで続けて報告する。
    std::string outlineMessage;
    if (!RenderingSettingsLoader::LoadOutlineSettings(m_Outlines, outlineMessage))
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
            const bool isAfterPlayer = object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged || object.Type == SceneObjectType::Goal;
            const BuildPhase objectPhase = (object.Type == SceneObjectType::Lucian) ? BuildPhase::Player :
                (isAfterPlayer ? BuildPhase::Actors : BuildPhase::Terrain);
            if (objectPhase != phase)
            {
                continue;
            }
            if (!CreateObject(game, object, error))
            {
                error = object.Id + ": " + error;
                return false;
            }
        }
        game.GetObjectManager().ApplyPendingObjects();
    }
    std::shared_ptr<PlayerGroundIndicator> indicator = std::make_shared<PlayerGroundIndicator>(GetPlayer(), game.GetCollisionSystem());
    if (!indicator->Initialize(groundIndicatorTexture, error)) return false;

    game.GetObjectManager().Add(indicator);
    game.GetObjectManager().ApplyPendingObjects();
    error.clear();
    return true;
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
    error = id + ": " + error;
    return false;
}

// 編集前後の配置を比較し、追加・削除・変更を現在の世界へ反映する。
bool SceneDefinitionApplier::ApplyChanges(Game& game, const SceneDefinition& definition, bool isSettingsChanged, std::string& error)
{
    if (definition.PlayerId != m_Definition.PlayerId)
    {
        error = "Reload the stage to replace its player.";
        return false;
    }
    // 複数操作が重なっても、成功した変更だけを配置に残す。
    SceneDefinition accepted = m_Definition;
    // 幾何の再作成が失敗した場合、対象オブジェクトの以前のモデルは各 setter が保持する。
    for (const SceneObjectDefinition& next : definition.Objects)
    {
        const SceneObjectDefinition* previous = m_Definition.FindObject(next.Id);
        if (!previous)
        {
            if (!CreateObject(game, next, error))
            {
                return RejectChanges(accepted, next.Id, error);
            }
            accepted.Objects.push_back(next);
            continue;
        }
        if (next.Type != previous->Type || next.BuildingIndex != previous->BuildingIndex)
        {
            error = "An existing object cannot change type.";
            return RejectChanges(accepted, next.Id, error);
        }
        std::shared_ptr<ObjectBase> object = FindObject(next.Id);
        // 遊びで消えた敵を、関係のない設定変更で復活させない。
        if (!object)
        {
            continue;
        }
        if (!IsSameGeometry(next, *previous) && !ResizeObject(*object, next, error))
        {
            return RejectChanges(accepted, next.Id, error);
        }
        if (!IsSameTransform(next.InitialTransform, previous->InitialTransform))
        {
            object->SetTransform(next.InitialTransform);
        }
        if (next.IsActive != previous->IsActive)
        {
            object->SetActive(next.IsActive);
        }
        if (next.CameraInteraction != previous->CameraInteraction)
        {
            ApplyCameraInteraction(*object, next.CameraInteraction);
        }
        if (next.Appearance != previous->Appearance)
        {
            const SceneObjectAppearanceSettings& appearance = (next.Appearance) ? *next.Appearance : m_Objects.at(next.Id).DefaultAppearance;
            ApplyAppearance(*object, appearance);
        }
        if (SceneObjectDefinition* saved = accepted.FindObject(next.Id))
        {
            *saved = next;
        }
    }
    for (const SceneObjectDefinition& previous : m_Definition.Objects)
    {
        if (!definition.FindObject(previous.Id))
        {
            if (std::shared_ptr<ObjectBase> object = FindObject(previous.Id))
            {
                game.GetObjectManager().Remove(*object);
            }
            m_Objects.erase(previous.Id);
        }
    }
    if (definition.CameraPosition != m_Definition.CameraPosition || definition.CameraTarget != m_Definition.CameraTarget)
    {
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            cameras->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
        }
    }
    m_Definition = definition;
    if (isSettingsChanged)
    {
        ++m_SettingsRevision;
    }
    error.clear();
    return true;
}
#endif

bool SceneDefinitionApplier::PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    bool isPlayerLoaded = false;
    bool isMeleeRobotLoaded = false;
    bool isRangedRobotLoaded = false;
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        if (cancelled.load()) return false;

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
            if (!EnemyRobotBase::PreloadResources(false, cancelled, error)) return false;
            isRangedRobotLoaded = true;
        }
    }
    error.clear();
    return !cancelled.load();
}
