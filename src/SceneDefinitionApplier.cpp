#include "SceneDefinitionApplier.h"

#if defined(_DEBUG)
#include <algorithm>
#endif
#include "Game.h"
#include "ObjectManager.h"
#include "StageGround.h"
#include "StagePlatform.h"
#include "StageRamp.h"
#include "StageCylinder.h"
#include "LucianCharacter.h"
#include "EnemyRobotMelee.h"
#include "EnemyRobotRanged.h"
#include "GoalObject.h"
#include "PlayerGroundIndicator.h"
#include "RenderingSettingsLoader.h"
#include "SceneName.h"
#if defined(_DEBUG)
#include "CameraManager.h"
#endif

namespace
{
    // 配置の外観設定を適用するため、対応する物件の外観を取得する。
    ModelAppearance* Appearance(ObjectBase& object)
    {
        if (auto* goal = dynamic_cast<GoalObject*>(&object)) return &goal->GetModelAppearance();
        if (auto* terrain = dynamic_cast<StageTerrainBase*>(&object)) return &terrain->GetModelAppearance();
        if (auto* player = dynamic_cast<LucianCharacter*>(&object)) return &player->GetModelAppearance();
        if (auto* enemy = dynamic_cast<EnemyRobotBase*>(&object)) return &enemy->GetModelAppearance();
        return nullptr;
    }

    void ApplyAppearance(ObjectBase& object, const SceneObjectAppearanceSettings& settings)
    {
        if (ModelAppearance* appearance = Appearance(object)) appearance->Parameters.Tint = settings.Tint;
    }

    // 物件本体と、Lucian が持つ剣・無人機へ class ごとの外輪郭を設定する。
    void ApplyOutline(ObjectBase& object, SceneObjectType type, const ObjectOutlineSettings& outlines)
    {
        if (ModelAppearance* appearance = Appearance(object)) appearance->Outline = outlines.Get(type);
        if (auto* player = dynamic_cast<LucianCharacter*>(&object))
            player->SetEquipmentOutlines(outlines.LucianSword, outlines.LucianDrone);
    }

#if defined(_DEBUG)
    bool SameTransform(const Transform& left, const Transform& right)
    {
        return left.GetPosition() == right.GetPosition() && left.GetScale() == right.GetScale() &&
            (left.GetRotation() - right.GetRotation()).LengthSquared() < 1.0e-10f;
    }

    bool SameGeometry(const SceneObjectDefinition& left, const SceneObjectDefinition& right)
    {
        return left.Size == right.Size && left.Radius == right.Radius && left.BottomLength == right.BottomLength &&
            left.TopLength == right.TopLength && left.TopPosition == right.TopPosition;
    }

    bool ResizeObject(ObjectBase& object, const SceneObjectDefinition& definition, std::string& error)
    {
        if (auto* goal = dynamic_cast<GoalObject*>(&object)) return goal->SetSize(definition.Size, error);
        if (auto* ground = dynamic_cast<StageGround*>(&object)) return ground->SetSize(definition.Size.x, definition.Size.z, error);
        if (auto* platform = dynamic_cast<StagePlatform*>(&object)) return platform->SetSize(definition.Size, error);
        if (auto* ramp = dynamic_cast<StageRamp*>(&object)) return ramp->SetSize(definition.Size.x, definition.Size.y,
            definition.BottomLength, definition.TopLength, definition.TopPosition, error);
        if (auto* cylinder = dynamic_cast<StageCylinder*>(&object)) return cylinder->SetSize(definition.Radius, definition.Size.y, error);
        return true;
    }
#endif

}

std::shared_ptr<ObjectBase> SceneDefinitionApplier::FindObject(const std::string& id) const
{
    const auto found = m_Objects.find(id);
    if (found == m_Objects.end()) return nullptr;
    std::shared_ptr<ObjectBase> object = found->second.Object.lock();
    return (object && !object->IsDestroyRequested()) ? object : nullptr;
}

#if defined(_DEBUG)
const SceneObjectAppearanceSettings* SceneDefinitionApplier::GetDefaultAppearance(const std::string& id) const
{
    const auto found = m_Objects.find(id);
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

// 物件の種類に応じて生成・初期化し、配置された外観と有効状態を設定する。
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
    case SceneObjectType::Goal:
    {
        auto goal = std::make_shared<GoalObject>(definition.Size, GetPlayer());
        goal->SetTransform(definition.InitialTransform);
        if (!goal->Initialize(error)) return false;
        object = goal;
        break;
    }
    case SceneObjectType::Lucian:
    {
        auto player = std::make_shared<LucianCharacter>(objects, collision);
        player->SetTransform(definition.InitialTransform);
        if (!player->Initialize(error)) return false;
        std::string message;
        LucianRenderingSettings renderingSettings;
        if (RenderingSettingsLoader::LoadLucianSettings(renderingSettings, message)) player->ApplyRenderingSettings(renderingSettings);
        else OutputDebugStringA((message + "\n").c_str());
        object = player;
        break;
    }
    case SceneObjectType::EnemyRobot:
    case SceneObjectType::EnemyRobotRanged:
    {
        std::shared_ptr<EnemyRobotBase> enemy;
        if (definition.Type == SceneObjectType::EnemyRobot)
            enemy = std::make_shared<EnemyRobotMelee>(objects, collision, GetPlayer(), game.GetParticleManager());
        else
            enemy = std::make_shared<EnemyRobotRanged>(objects, collision, GetPlayer(), game.GetParticleManager(), game.GetBulletManager());
        enemy->SetTransform(definition.InitialTransform);
        if (!enemy->Initialize(error)) return false;
        object = enemy;
        break;
    }
    }
    if (terrain)
    {
        terrain->SetTransform(definition.InitialTransform);
        if (!terrain->Initialize(error)) return false;
        object = terrain;
    }
    if (!object) { error = "Unsupported stage object type."; return false; }
    Binding binding;
    binding.Object = object;
#if defined(_DEBUG)
    if (const ModelAppearance* appearance = Appearance(*object))
    {
        binding.DefaultAppearance.Tint = appearance->Parameters.Tint;
    }
#endif
    ApplyOutline(*object, definition.Type, m_Outlines);
    if (definition.Appearance) ApplyAppearance(*object, *definition.Appearance);
    object->SetActive(definition.Active);
    objects.Add(object);
    m_Objects[definition.Id] = std::move(binding);
    return true;
}

bool SceneDefinitionApplier::CreateObjects(Game& game, const SceneDefinition& definition, std::string& error)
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
            const bool afterPlayer = object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged || object.Type == SceneObjectType::Goal;
            const BuildPhase objectPhase = (object.Type == SceneObjectType::Lucian) ? BuildPhase::Player :
                (afterPlayer ? BuildPhase::Actors : BuildPhase::Terrain);
            if (objectPhase != phase) continue;
            if (!CreateObject(game, object, error)) { error = object.Id + ": " + error; return false; }
        }
        game.GetObjectManager().ApplyPendingObjects();
    }
    auto indicator = std::make_shared<PlayerGroundIndicator>(GetPlayer(), game.GetCollisionSystem());
    if (!indicator->Initialize(error)) return false;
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
        const std::shared_ptr<ObjectBase> object = FindObject(definition.Id);
        if (object) ApplyOutline(*object, definition.Type, m_Outlines);
    }
}

// 編集前後の配置を比較し、追加・削除・変更を現在の世界へ反映する。
bool SceneDefinitionApplier::ApplyChanges(Game& game, const SceneDefinition& definition, bool settingsChanged, std::string& error)
{
    if (definition.PlayerId != m_Definition.PlayerId) { error = "Reload the stage to replace its player."; return false; }
    // 複数操作が重なっても、成功した変更だけを配置に残す。
    SceneDefinition accepted = m_Definition;
    const auto fail = [&](const std::string& id)
    {
        m_Definition = std::move(accepted);
        error = id + ": " + error;
        return false;
    };
    // 幾何の再作成が失敗した場合、対象物件の以前のモデルは各 setter が保持する。
    for (const SceneObjectDefinition& next : definition.Objects)
    {
        const auto previous = std::find_if(m_Definition.Objects.begin(), m_Definition.Objects.end(),
            [&next](const SceneObjectDefinition& value) { return value.Id == next.Id; });
        if (previous == m_Definition.Objects.end())
        {
            if (!CreateObject(game, next, error)) return fail(next.Id);
            accepted.Objects.push_back(next);
            continue;
        }
        if (next.Type != previous->Type) { error = "An existing object cannot change type."; return fail(next.Id); }
        std::shared_ptr<ObjectBase> object = FindObject(next.Id);
        // 遊びで消えた敵を、関係のない設定変更で復活させない。
        if (!object) continue;
        if (!SameGeometry(next, *previous) && !ResizeObject(*object, next, error)) return fail(next.Id);
        if (!SameTransform(next.InitialTransform, previous->InitialTransform)) object->SetTransform(next.InitialTransform);
        if (next.Active != previous->Active) object->SetActive(next.Active);
        if (next.Appearance != previous->Appearance)
        {
            const SceneObjectAppearanceSettings& appearance = (next.Appearance) ? *next.Appearance : m_Objects.at(next.Id).DefaultAppearance;
            ApplyAppearance(*object, appearance);
        }
        const auto saved = std::find_if(accepted.Objects.begin(), accepted.Objects.end(),
            [&next](const SceneObjectDefinition& value) { return value.Id == next.Id; });
        if (saved != accepted.Objects.end()) *saved = next;
    }
    for (const SceneObjectDefinition& previous : m_Definition.Objects)
    {
        if (std::none_of(definition.Objects.begin(), definition.Objects.end(),
            [&previous](const SceneObjectDefinition& value) { return value.Id == previous.Id; }))
        {
            if (std::shared_ptr<ObjectBase> object = FindObject(previous.Id)) game.GetObjectManager().Remove(*object);
            m_Objects.erase(previous.Id);
        }
    }
    if (definition.CameraPosition != m_Definition.CameraPosition || definition.CameraTarget != m_Definition.CameraTarget)
        CameraManager::GetInstance()->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
    m_Definition = definition;
    if (settingsChanged) ++m_SettingsRevision;
    error.clear();
    return true;
}
#endif

bool SceneDefinitionApplier::PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    bool playerLoaded = false;
    bool robotLoaded = false;
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        if (cancelled.load()) return false;
        if (object.Type == SceneObjectType::Lucian && !playerLoaded)
        {
            if (!LucianCharacter::PreloadResources(cancelled, error)) return false;
            playerLoaded = true;
        }
        if ((object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged) && !robotLoaded)
        {
            if (!EnemyRobotBase::PreloadResources(cancelled, error)) return false;
            robotLoaded = true;
        }
    }
    error.clear();
    return !cancelled.load();
}
