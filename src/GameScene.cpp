#include "GameScene.h"

#include <Windows.h>
#include <memory>
#include <utility>
#include "Game.h"
#include "PlayableCharacterBase.h"
#include "SceneDefinitionApplier.h"
#include "ObjectManager.h"
#include "CameraManager.h"
#include "SceneDefinitionLoader.h"

using namespace DirectX::SimpleMath;

GameScene::GameScene(SceneDefinition definition, std::string sourcePath)
    : m_Definition(std::move(definition)), m_SourcePath(std::move(sourcePath)), m_LoadFromFile(false)
{
}

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error)) return false;
    if (!m_UIManager.Initialize(error)) return false;
    if (m_LoadFromFile && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;
    m_AreaController.Reset();
    // 光源の正式な設定元はステージ配置だけにする。
    ApplyAreaLightingSettings(m_Definition.LightingProfiles.at(m_Definition.DefaultLightingProfileId));
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    if (!m_DefinitionApplier->CreateObjects(game, m_Definition, error)) return false;
    const std::shared_ptr<PlayableCharacterBase> player = m_DefinitionApplier->GetPlayer();
    m_Player = player;
    ObjectManager& objects = game.GetObjectManager();
    CollisionSystem& collision = game.GetCollisionSystem();
    m_Definition = {};

    // 相機を初期化し、出生位置の区画設定を一度だけ適用する。
    std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    const AreaCameraSettings& cameraSettings = GetDefinition().CameraProfiles.at(GetDefinition().DefaultCameraProfileId);
    cameras->GetCamera().SetView(GetDefinition().CameraPosition, GetDefinition().CameraTarget);
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(cameraSettings.FieldOfViewDegrees),
        GetDefinition().NearPlane, GetDefinition().FarPlane);
    cameras->ConfigureGameplay(objects, collision, player);
    if (!cameras->ApplyAreaCameraSettings(cameraSettings))
    {
        error = "Invalid initial area camera settings.";
        return false;
    }
#if defined(_DEBUG)
    m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
#endif
    ApplyPlayerAreaSettings(game);
    return true;
}

const SceneDefinition& GameScene::GetDefinition() const
{
    return (m_DefinitionApplier) ? m_DefinitionApplier->GetAppliedDefinition() : m_Definition;
}

const StageAreaDefinition* GameScene::GetCurrentArea() const
{
    const std::optional<std::size_t> index = m_AreaController.GetCurrentAreaIndex();
    return (index && *index < GetDefinition().StageAreas.size()) ? &GetDefinition().StageAreas[*index] : nullptr;
}

void GameScene::Update(Game& game, float deltaTime)
{
    (void)deltaTime;
#if defined(_DEBUG)
    if (m_DefinitionApplier && m_AppliedSettingsRevision != m_DefinitionApplier->GetSettingsRevision())
    {
        m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
        m_AreaController.Reset();
        const SceneDefinition& definition = GetDefinition();
        ApplyAreaLightingSettings(definition.LightingProfiles.at(definition.DefaultLightingProfileId));
        Camera& camera = CameraManager::GetInstance()->GetCamera();
        camera.SetPerspective(camera.GetFieldOfView(), definition.NearPlane, definition.FarPlane);
    }
#endif

    ApplyPlayerAreaSettings(game);
}

void GameScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    m_ActionHints.clear();
    // 衝突・死亡・削除まで反映した現在のプレイヤーから、表示用の値だけを取得する。
    const std::shared_ptr<PlayableCharacterBase> player = game.GetSceneDefinitionApplier().GetPlayer();
    if (!player || !player->IsActive()) return;
    GameUIState state;
    state.Health = player->GetHealth();
    state.MaxHealth = player->GetMaxHealth();
    if (player->IsAlive())
    {
        state.LockOnPosition = player->GetLockOnTargetPosition();
        if (!game.IsPaused()) player->GetActionHints(m_ActionHints);
    }
    state.ActionHints = m_ActionHints;
    m_UIManager.Draw(renderer, camera, input, state);
}

void GameScene::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get() || !cameras->IsGameplayCameraActive()) return;
    if (const std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetTransform().GetPosition(), GetDefinition()))
    {
        if (!cameras->ApplyAreaCameraSettings(*selection->CameraSettings))
        {
            m_AreaController.Reset();
            OutputDebugStringA("Invalid area camera settings; keeping the previous settings.\n");
            return;
        }
        player->ApplyAreaMovementSettings(selection->MovementSettings);
        ApplyAreaLightingSettings(*selection->LightingSettings);
    }
}

bool GameScene::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;
    if (m_LoadFromFile)
    {
        if (!SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;
        m_LoadFromFile = false;
    }
    return SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error);
}
