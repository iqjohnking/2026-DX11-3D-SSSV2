#include "Scene/Stage/StageController.h"

#include <cmath>
#include <utility>
#include <vector>

#include <Windows.h>

#include "Camera/CameraManager.h"

#include "Core/Game.h"
#include "Core/HitStop.h"
#include "Object/Character/EnemyManager.h"

#include "Collision/HitInfo.h"

#include "Object/Terrain/StageDoor.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/ObjectManager.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"

using DirectX::SimpleMath::Vector3;

// ===== 準備 =====

StageController::StageController(SceneDefinition definition, std::string sourcePath)
    : m_Definition(std::move(definition)), m_SourcePath(std::move(sourcePath)), m_IsFileLoadPending(false)
{
}

bool StageController::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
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

bool StageController::Initialize(Game& game, std::string& error)
{
    if (m_IsFileLoadPending && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;

    if (!m_GroundIndicatorTexture)
    {
        error = "StageController: ground indicator texture is not loaded.";
        return false;
    }

    m_AreaController.Reset();
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    m_Cutscenes.Initialize(game, *m_DefinitionApplier);
    if (!m_DefinitionApplier->CreateObjects(game, m_Definition, m_GroundIndicatorTexture, error)) return false;
    m_GroundIndicatorTexture.reset();
    m_Progress = std::make_shared<StageProgress>();
    game.GetEnemies().SetDefeatListener([progress = std::weak_ptr<StageProgress>(m_Progress)](std::uint64_t enemyId, const std::string& id)
    {
        if (const std::shared_ptr<StageProgress> current = progress.lock())
        {
            current->RecordDefeat(enemyId, id);
        }
    });
    BindCharacterFeedback();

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
    cameras->ConfigureGameplay(game.GetObjectManager(), player);
    if (!cameras->ApplyAreaCameraSettings(cameraSettings))
    {
        error = "Invalid initial area camera settings.";
        return false;
    }
#if defined(_DEBUG)
    m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
#endif
    m_Mechanisms.Initialize(definition, *m_DefinitionApplier);
    const std::optional<StageAreaSelection> selection = ApplyPlayerAreaSettings(game);
    m_AreaRequest = AreaRequest{
        selection ? selection->LightingSettings : definition.GetResolvedLighting(definition.DefaultLightingProfileId), 0.0f,
        selection ? selection->Weather : definition.DefaultWeather };
    return true;
}

// ===== 毎フレーム =====

void StageController::Update(Game& game, float deltaTime)
{
    if (!IsGameplayActive() || !m_DefinitionApplier) return;

    UpdateGameplay(game);
    // このフレームで演出が始まったら、扉は UpdatePresentation で進める。
    if (IsGameplayActive() && !game.IsPaused())
    {
        UpdateDoors(deltaTime);
    }
}

void StageController::UpdatePresentation(float realDeltaTime)
{
    m_Cutscenes.Update(realDeltaTime);
    m_FlowController.UpdatePresentation(realDeltaTime, m_Cutscenes);
    UpdateDoors(realDeltaTime);
    // 演出が開いたロックで次の演出が待っていれば、遊びへ戻さずに続けて再生する。
    if (m_FlowController.IsGameplayActive())
    {
        m_Mechanisms.PlayPendingCutscene(m_Cutscenes);
    }
}

// ===== 細部 =====

void StageController::UpdateGameplay(Game& game)
{
    // 編集停止中も Area 設定を反映するが、クリア条件は進めない。
#if defined(_DEBUG)
    if (!game.IsPaused())
#endif
    {
        if (m_FlowController.ProcessConditions(*m_DefinitionApplier, m_Cutscenes)) return;
    }

    bool isLightingSnapRequested = false;
#if defined(_DEBUG)
    if (m_AppliedObjectRevision != m_DefinitionApplier->GetObjectRevision())
    {
        m_AppliedObjectRevision = m_DefinitionApplier->GetObjectRevision();
        // 編集で追加したキャラクターにも、配置時と同じ被弾の反応をつなぐ。
        BindCharacterFeedback();
    }
    if (m_AppliedSettingsRevision != m_DefinitionApplier->GetSettingsRevision())
    {
        m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
        m_AreaController.Reset();
        const SceneDefinition& definition = GetDefinition();
        m_Mechanisms.Rebuild(definition);
        isLightingSnapRequested = true;
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            Camera& camera = cameras->GetCamera();
            camera.SetPerspective(camera.GetFieldOfView(), definition.NearPlane, definition.FarPlane);
        }
    }
#endif
    // 編集で設定が変わった時は、漸変せずにすぐ反映する。
    if (const std::optional<StageAreaSelection> selection = ApplyPlayerAreaSettings(game))
    {
        m_AreaRequest = AreaRequest{ selection->LightingSettings, isLightingSnapRequested ? 0.0f : selection->LightingBlendSeconds, selection->Weather };
    }
    else if (isLightingSnapRequested)
    {
        const SceneDefinition& definition = GetDefinition();
        m_AreaRequest = AreaRequest{ definition.GetResolvedLighting(definition.DefaultLightingProfileId), 0.0f, definition.DefaultWeather };
    }
    // 敵は配置した位置の区域を一度だけ受け取る。演出や編集で後から足した敵もここで拾う。
    for (const EnemyManager::Entry& entry : game.GetEnemies().GetEntries())
    {
        if (entry.Enemy->IsAreaAssigned()) continue;

        // 新しい選択器は、必ずその位置の設定を返す。
        const SceneDefinition& definition = GetDefinition();
        StageAreaController selector;
        const StageAreaSelection selection = *selector.Update(entry.Enemy->GetWorldPosition(), definition);
        // 区域の外の敵は制限しない。同じ軌道を使う区域は、まとめて一つの戦闘範囲にする。
        std::vector<BoundingBoxAABB> engageBounds;
        if (const std::optional<std::size_t> index = selector.GetCurrentAreaIndex())
        {
            const StageAreaDefinition& own = definition.StageAreas[*index];
            engageBounds.push_back(own.Bounds);
            for (const StageAreaDefinition& area : definition.StageAreas)
            {
                if (!own.RailPathId.empty() && area.RailPathId == own.RailPathId)
                {
                    engageBounds.push_back(area.Bounds);
                }
            }
        }
        entry.Enemy->AssignArea(selection.MovementSettings, std::move(engageBounds));
    }
    if (!game.IsPaused())
    {
        const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
        if (player && player->IsActive() && player->IsAlive())
        {
            m_Mechanisms.UpdateRules(*m_Progress);
        }
        m_Mechanisms.PlayPendingCutscene(m_Cutscenes);
    }
}

void StageController::SkipCutscene()
{
    if (m_Cutscenes.Skip())
    {
        m_FlowController.UpdatePresentation(0.0f, m_Cutscenes);
    }
}

const SceneDefinition& StageController::GetDefinition() const
{
    if (m_DefinitionApplier)
    {
        return m_DefinitionApplier->GetAppliedDefinition();
    }
    return m_Definition;
}

std::shared_ptr<PlayableCharacterBase> StageController::GetPlayer() const
{
    if (m_DefinitionApplier)
    {
        return m_DefinitionApplier->GetPlayer();
    }
    return nullptr;
}

const StageAreaDefinition* StageController::GetCurrentArea() const
{
    const std::optional<std::size_t> index = m_AreaController.GetCurrentAreaIndex();
    if (index && *index < GetDefinition().StageAreas.size())
    {
        return &GetDefinition().StageAreas[*index];
    }
    return nullptr;
}

void StageController::BindCharacterFeedback()
{
    if (!m_DefinitionApplier) return;

    // 同じ通知先で上書きするので、編集のたびに全員へ付け直してよい。
    for (const SceneObjectDefinition& definition : GetDefinition().Objects)
    {
        const std::shared_ptr<CharacterBase> character = std::dynamic_pointer_cast<CharacterBase>(m_DefinitionApplier->FindObject(definition.Id));
        if (!character)
        {
            continue;
        }
        character->SetHitListener([](const CharacterBase& victim, const HitInfo& hit)
        {
            HitStop::Request(victim.GetFaction(), hit.Attack);
            if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
            {
                cameras->RequestShake(hit.Attack.Strength);
            }
        });
    }
}

void StageController::UpdateDoors(float deltaTime)
{
    for (const SceneObjectDefinition& definition : GetDefinition().Objects)
    {
        if (definition.Type != SceneObjectType::StageDoor) continue;

        if (const std::shared_ptr<StageDoor> door = std::dynamic_pointer_cast<StageDoor>(m_DefinitionApplier->FindObject(definition.Id)))
        {
            door->UpdateOpening(deltaTime);
        }
    }
}

std::optional<StageAreaSelection> StageController::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() || !cameras ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get()) return std::nullopt;
    if (std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetWorldPosition(), GetDefinition()))
    {
        if (selection->CameraSettings)
        {
            const bool isCameraMovementBasisChanged = cameras->IsAreaCameraMovementBasisChanged(*selection->CameraSettings);
            if (cameras->ApplyAreaCameraSettings(*selection->CameraSettings))
            {
                player->ApplyAreaMovementSettings(selection->MovementSettings, isCameraMovementBasisChanged);
                return selection;
            }
        }
        m_AreaController.Reset();
        OutputDebugStringA("Invalid area camera settings; keeping the previous settings.\n");
    }
    return std::nullopt;
}
