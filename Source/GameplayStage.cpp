#include "GameplayStage.h"

#include <Windows.h>
#include <utility>
#include "CameraManager.h"
#include "Game.h"
#include "ObjectManager.h"
#include "PlayableCharacterBase.h"
#include "SceneDefinitionApplier.h"
#include "SceneDefinitionLoader.h"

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
    return SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error);
}

bool GameplayStage::Initialize(Game& game, const AreaLightingSettings*& outLighting, std::string& error)
{
    outLighting = nullptr;
    if (m_IsFileLoadPending && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;
    m_AreaController.Reset();
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    if (!m_DefinitionApplier->CreateObjects(game, m_Definition, error)) return false;
    const std::shared_ptr<PlayableCharacterBase> player = m_DefinitionApplier->GetPlayer();
    m_Player = player;
    if (!m_FlowController.Initialize(player, error)) return false;
    m_Definition = {};

    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras)
    {
        error = "CameraManager is unavailable.";
        return false;
    }
    const SceneDefinition& definition = GetDefinition();
    const AreaCameraSettings& cameraSettings = definition.CameraProfiles.at(definition.DefaultCameraProfileId);
    cameras->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(cameraSettings.FieldOfViewDegrees), definition.NearPlane, definition.FarPlane);
    cameras->ConfigureGameplay(game.GetObjectManager(), game.GetCollisionSystem(), player);
    if (!cameras->ApplyAreaCameraSettings(cameraSettings))
    {
        error = "Invalid initial area camera settings.";
        return false;
    }
#if defined(_DEBUG)
    m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
#endif
    outLighting = &definition.LightingProfiles.at(definition.DefaultLightingProfileId);
    if (const AreaLightingSettings* lighting = ApplyPlayerAreaSettings(game))
    {
        outLighting = lighting;
    }
    return true;
}

const SceneDefinition& GameplayStage::GetDefinition() const
{
    return (m_DefinitionApplier) ? m_DefinitionApplier->GetAppliedDefinition() : m_Definition;
}

std::shared_ptr<PlayableCharacterBase> GameplayStage::GetPlayer() const
{
    return (m_DefinitionApplier) ? m_DefinitionApplier->GetPlayer() : nullptr;
}

const StageAreaDefinition* GameplayStage::GetCurrentArea() const
{
    const std::optional<std::size_t> index = m_AreaController.GetCurrentAreaIndex();
    return (index && *index < GetDefinition().StageAreas.size()) ? &GetDefinition().StageAreas[*index] : nullptr;
}

const AreaLightingSettings* GameplayStage::Update(Game& game)
{
    if (!IsGameplayActive() || !m_DefinitionApplier) return nullptr;
    if (m_FlowController.ProcessConditions(*m_DefinitionApplier)) return nullptr;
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
        game.GetObjectManager().FindObject(player->GetId()) != player.get() || !cameras->IsGameplayCameraActive()) return nullptr;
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
