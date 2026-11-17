#include "Scene/Stage/GameplayStage.h"

#include <utility>

#include <Windows.h>

#include "Camera/CameraManager.h"

#include "Core/Game.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/ObjectManager.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"

GameplayStage::GameplayStage(SceneDefinition definition, std::string sourcePath)
    : m_Definition(std::move(definition)), m_SourcePath(std::move(sourcePath)), m_IsFileLoadPending(false)
{
}

bool GameplayStage::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;

    if (m_IsFileLoadPending)
    {
        if (!SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;

        m_IsFileLoadPending = false;
    }
    if (!SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error)) return false;
    if (cancelled.load()) return false;

    m_GroundIndicatorTexture = PlayerGroundIndicator::LoadCircleTexture(error);
    return m_GroundIndicatorTexture && !cancelled.load();
}

const AreaLightingSettings* GameplayStage::Initialize(Game& game, std::string& error)
{
    if (m_IsFileLoadPending && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return nullptr;

    m_AreaController.Reset();
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    if (!m_DefinitionApplier->CreateObjects(game, m_Definition, m_GroundIndicatorTexture, error)) return nullptr;
    m_GroundIndicatorTexture.reset();

    const std::shared_ptr<PlayableCharacterBase> player = m_DefinitionApplier->GetPlayer();
    m_Player = player;
    if (!m_FlowController.Initialize(player, error)) return nullptr;

    m_Definition = {};

    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras)
    {
        error = "CameraManager is unavailable.";
        return nullptr;
    }
    const SceneDefinition& definition = GetDefinition();
    const AreaCameraSettings& cameraSettings = definition.CameraProfiles.at(definition.DefaultCameraProfileId);
    cameras->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(cameraSettings.FieldOfViewDegrees), definition.NearPlane, definition.FarPlane);
    cameras->ConfigureGameplay(game.GetObjectManager(), game.GetCollisionSystem(), player);
    if (!cameras->ApplyAreaCameraSettings(cameraSettings))
    {
        error = "Invalid initial area camera settings.";
        return nullptr;
    }
#if defined(_DEBUG)
    m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
#endif
    if (const AreaLightingSettings* lighting = ApplyPlayerAreaSettings(game))
    {
        return lighting;
    }
    return &definition.LightingProfiles.at(definition.DefaultLightingProfileId);
}

const SceneDefinition& GameplayStage::GetDefinition() const
{
    if (m_DefinitionApplier)
    {
        return m_DefinitionApplier->GetAppliedDefinition();
    }
    return m_Definition;
}

std::shared_ptr<PlayableCharacterBase> GameplayStage::GetPlayer() const
{
    if (m_DefinitionApplier)
    {
        return m_DefinitionApplier->GetPlayer();
    }
    return nullptr;
}

const StageAreaDefinition* GameplayStage::GetCurrentArea() const
{
    const std::optional<std::size_t> index = m_AreaController.GetCurrentAreaIndex();
    if (index && *index < GetDefinition().StageAreas.size())
    {
        return &GetDefinition().StageAreas[*index];
    }
    return nullptr;
}

const AreaLightingSettings* GameplayStage::Update(Game& game)
{
    if (!IsGameplayActive() || !m_DefinitionApplier) return nullptr;

    // 編集停止中も Area 設定を反映するが、クリア条件は進めない。
#if defined(_DEBUG)
    if (!game.IsPaused())
#endif
    {
        if (m_FlowController.ProcessConditions(*m_DefinitionApplier)) return nullptr;
    }

    const AreaLightingSettings* lighting = nullptr;
#if defined(_DEBUG)
    if (m_AppliedSettingsRevision != m_DefinitionApplier->GetSettingsRevision())
    {
        m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
        m_AreaController.Reset();
        const SceneDefinition& definition = GetDefinition();
        lighting = &definition.LightingProfiles.at(definition.DefaultLightingProfileId);
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            Camera& camera = cameras->GetCamera();
            camera.SetPerspective(camera.GetFieldOfView(), definition.NearPlane, definition.FarPlane);
        }
    }
#endif
    if (const AreaLightingSettings* areaLighting = ApplyPlayerAreaSettings(game))
    {
        lighting = areaLighting;
    }
    return lighting;
}

const AreaLightingSettings* GameplayStage::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() || !cameras ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get()) return nullptr;
    if (const std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetTransform().GetPosition(), GetDefinition()))
    {
        if (!selection->CameraSettings || !selection->LightingSettings || !cameras->ApplyAreaCameraSettings(*selection->CameraSettings))
        {
            m_AreaController.Reset();
            OutputDebugStringA("Invalid area camera settings; keeping the previous settings.\n");
            return nullptr;
        }
        player->ApplyAreaMovementSettings(selection->MovementSettings);
        return selection->LightingSettings;
    }
    return nullptr;
}
