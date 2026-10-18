#include "GameScene.h"

#include <memory>
#include "StageGround.h"
#include "StagePlatform.h"
#include "StageRamp.h"
#include "StageCylinder.h"
#include "LucianCharacter.h"
#include "EnemyRobot.h"
#include "PlayerGroundIndicator.h"
#include "Game.h"
#include "ObjectManager.h"
#include "CameraManager.h"
#include "RenderingSettings.h"
#include "SceneDefinitionLoader.h"

using namespace DirectX::SimpleMath;

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneDefinitionLoader::Load("assets/stage/v2_test.json", m_Definition, error)) return false;
    m_AreaController.Reset();
    // 1. ステージの既定光源へ保存設定を重ね、区画を離れた時に戻す値をここで確定する。
    AreaLightingSettings& defaultLighting = m_Definition.LightingProfiles.at(m_Definition.DefaultLightingProfileId);
    ApplyAreaLightingSettings(defaultLighting);
    if (!SceneBase::Initialize(game, error)) return false;
    defaultLighting = AreaLightingSettings{GetDirectionalLight(), GetToonSettings()};
    ObjectManager& objects = game.GetObjectManager();
    CollisionSystem& collision = game.GetCollisionSystem();
    // 2. 地形を初期化する。素材の準備は各物件が担当する。
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        std::shared_ptr<StageTerrainBase> terrain;
        switch (definition.Type)
        {
        case SceneObjectType::StageGround:
            terrain = std::make_shared<StageGround>(definition.Size.x, definition.Size.z);
            break;
        case SceneObjectType::StagePlatform:
            terrain = std::make_shared<StagePlatform>(definition.Size.x, definition.Size.y, definition.Size.z);
            break;
        case SceneObjectType::StageRamp:
            terrain = std::make_shared<StageRamp>(definition.Size.x, definition.Size.y,
                definition.BottomLength, definition.TopLength, definition.TopPosition);
            break;
        case SceneObjectType::StageCylinder:
            terrain = std::make_shared<StageCylinder>(definition.Radius, definition.Size.y);
            break;
        default:
            continue;
        }
        terrain->SetTransform(definition.InitialTransform);
        if (!terrain->Initialize(error)) { error = definition.Id + ": " + error; return false; }
        terrain->SetActive(definition.Active);
        objects.Add(terrain);
    }
    // 3. 地形を正式登録してから、接地を調べるキャラクターを初期化する。
    objects.ApplyPendingObjects();
    // JSON 内の並び順に依存せず、敵の追従先となるプレイヤーを先に用意する。
    std::shared_ptr<LucianCharacter> player;
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        if (definition.Id != m_Definition.PlayerId) continue;
        player = std::make_shared<LucianCharacter>(100, objects, collision);
        player->SetTransform(definition.InitialTransform);
        if (!player->Initialize(error)) { error = definition.Id + ": " + error; return false; }
        std::string settingsMessage;
        if (!RenderingSettings::LoadLucianSettings(GetName(), *player, settingsMessage))
            OutputDebugStringA((settingsMessage + "\n").c_str());
        objects.Add(player);
    }
    m_Player = player;
    objects.ApplyPendingObjects();
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        if (definition.Type != SceneObjectType::EnemyRobot) continue;
        auto enemy = std::make_shared<EnemyRobot>(objects, collision, player, game.GetParticleManager());
        enemy->SetTransform(definition.InitialTransform);
        if (!enemy->Initialize(error)) { error = definition.Id + ": " + error; return false; }
        enemy->SetActive(definition.Active);
        objects.Add(enemy);
    }
    // 接地マーカーはプレイヤーに付随する表示で、配置物件としては保存しない。
    auto indicator = std::make_shared<PlayerGroundIndicator>(player, collision);
    if (!indicator->Initialize(error)) return false;
    objects.Add(indicator);
    // 4. 全物件を正式登録し、相機の追従先と出生区画を参照できる状態にする。
    objects.ApplyPendingObjects();

    // 5. 相機を初期化し、出生位置の区画設定を一度だけ適用する。
    std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    const AreaCameraSettings& cameraSettings = m_Definition.CameraProfiles.at(m_Definition.DefaultCameraProfileId);
    cameras->GetCamera().SetView(m_Definition.CameraPosition, m_Definition.CameraTarget);
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(cameraSettings.FieldOfViewDegrees),
        m_Definition.NearPlane, m_Definition.FarPlane);
    cameras->ConfigureGameplay(objects, collision, player);
    cameras->ApplyAreaCameraSettings(cameraSettings);
    ApplyPlayerAreaSettings(game);
    return true;
}

void GameScene::Update(Game& game, float deltaTime)
{
    (void)deltaTime;
    ApplyPlayerAreaSettings(game);
}

void GameScene::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get() || !cameras->IsGameplayCameraActive()) return;
    if (const std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetTransform().GetPosition(), m_Definition))
    {
        player->ApplyAreaMovementSettings(selection->MovementSettings);
        cameras->ApplyAreaCameraSettings(*selection->CameraSettings);
        ApplyAreaLightingSettings(*selection->LightingSettings);
    }
}
