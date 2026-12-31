#include "Scene/Stage/StageController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <Windows.h>

#include "Camera/CameraManager.h"

#include "Core/Game.h"
#include "Core/CombatFeedback.h"
#include "Cutscene/CutsceneLoader.h"
#include "Object/Character/EnemyManager.h"

#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/Character/VictoryAnimationSettings.h"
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
        if (!SceneDefinitionLoader::LoadMainStage(m_SourcePath, m_Definition, error)) return false;

        m_IsFileLoadPending = false;
    }
    if (!SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error)) return false;
    if (cancelled.load()) return false;

    m_GroundIndicatorTexture = PlayerGroundIndicator::LoadCircleTexture(error);
    return m_GroundIndicatorTexture && !cancelled.load();
}

bool StageController::Initialize(Game& game, std::string& error)
{
    if (m_IsFileLoadPending && !SceneDefinitionLoader::LoadMainStage(m_SourcePath, m_Definition, error)) return false;

    if (!m_GroundIndicatorTexture)
    {
        error = "StageController: ground indicator texture is not loaded.";
        return false;
    }

    m_AreaController.Reset();
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    m_Cutscenes.Initialize(game, *m_DefinitionApplier, &m_Mechanisms);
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
    m_Outcome = Outcome::Playing;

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
        selection ? selection->LightingSettings : definition.LightingProfiles.at(definition.DefaultLightingProfileId), 0.0f,
        selection ? selection->Environment : definition.EnvironmentProfiles.at(definition.DefaultEnvironmentProfileId), 0.0f,
        selection ? selection->Weather : definition.DefaultWeather };

    // 訓練場では登場演出を省き、すぐに戦闘を始める。
    m_RespawnWaitSeconds.clear();
    if (definition.Training)
    {
        game.GetEnemies().SetCombatEnabled(true);
        return true;
    }

#if defined(_DEBUG)
    // F3 でタイトル背景を配置用のゲーム画面として開く場合、登場演出はない。
    const auto fileName = m_SourcePath.substr(m_SourcePath.find_last_of("/\\") + 1);
    if (m_IsIntroOmitted || fileName.starts_with("title_")) return true;
#endif
    // 登場演出。終わるまで操作と敵の行動を止める。
    const auto intro = definition.PreparedCutscenes.find("stage_intro");
    if (intro == definition.PreparedCutscenes.end() || !m_Cutscenes.Play(intro->second))
    {
        error = "StageController: cutscene_stage_intro.json could not be started.";
        return false;
    }
    return true;
}

// ===== 毎フレーム =====

void StageController::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    if (!IsGameplayActive() || !m_DefinitionApplier) return;

#if defined(_DEBUG)
    if (IsWaitingForEditorCamera()) return;
#endif
    UpdateGameplay(game);
#if defined(_DEBUG)
    if (IsWaitingForEditorCamera()) return;
#endif
    // このフレームで演出が始まったら、扉は UpdatePresentation で進める。
    if (IsGameplayActive() && !game.IsPaused())
    {
        // 扉は世界の速度に合わせ、訓練の再出現は実時間で数える。
        m_Mechanisms.UpdateDoors(gameDeltaTime);
        UpdateTraining(game, realDeltaTime);
    }
}

void StageController::UpdatePresentation(float realDeltaTime)
{
    m_Cutscenes.Update(realDeltaTime);
    UpdateOutcome(realDeltaTime);
    m_Mechanisms.UpdateDoors(realDeltaTime);
    // 長押しの途中で終わっても、次の演出には入力を引き継がない。
    if (!m_Cutscenes.IsPlaying())
    {
        m_CutsceneSkip.ResetInput();
        PlayNextCutscene();
    }
}

// 勝敗 → F3 の編集 → 区域 → 機関の順に進める。
void StageController::UpdateGameplay(Game& game)
{
    // 編集停止中も Area 設定を反映するが、勝敗と機関は進めない。
#if defined(_DEBUG)
    if (!game.IsPaused())
#endif
    {
        KillFallenCharacters(game);
        if (CheckDefeat()) return;
    }
    bool isLightingSnapRequested = false;
#if defined(_DEBUG)
    isLightingSnapRequested = ApplyEditorChanges();
#endif
    UpdatePlayerArea(game, isLightingSnapRequested);
    AssignEnemyAreas(game);
    if (!game.IsPaused())
    {
        const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
        if (player && player->IsActive() && player->IsAlive())
        {
            m_Mechanisms.UpdateRules(*m_Progress);
        }
        PlayNextCutscene();
    }
}

void StageController::UpdateCutsceneSkip(const CutsceneSkipSettings& settings, float realDeltaTime)
{
    if (m_CutsceneSkip.Update(m_Cutscenes, settings, realDeltaTime))
    {
        UpdateOutcome(0.0f);
    }
}

// ===== 勝敗 =====

void StageController::KillFallenCharacters(Game& game)
{
    const std::optional<StageBoundarySettings>& boundary = GetDefinition().Boundary;
    if (!boundary) return;

    // 倒す処理が物体の一覧を変えても安全なよう、先に集める。
    std::vector<std::shared_ptr<CharacterBase>> fallen;
    for (const std::shared_ptr<ObjectBase>& object : game.GetObjectManager().GetObjects())
    {
        const std::shared_ptr<CharacterBase> character = std::dynamic_pointer_cast<CharacterBase>(object);
        if (character && character->IsAlive() && character->GetWorldPosition().y < boundary->FallDeathHeight)
        {
            fallen.push_back(character);
        }
    }
    for (const std::shared_ptr<CharacterBase>& character : fallen)
    {
        character->Kill();
    }
}

bool StageController::CheckDefeat()
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (m_Outcome != Outcome::Playing || !player || player->GetHealth() > 0 || !player->IsDeathPresentationFinished()) return false;

    m_Outcome = Outcome::GameOver;
    return true;
}

#if defined(_DEBUG)
bool StageController::IsWaitingForEditorCamera() const
{
    if (!IsGameplayActive() || !m_Mechanisms.HasPendingCutscene()) return false;
    const auto cameras = CameraManager::GetInstance();
    return cameras && cameras->IsEditorCameraActive();
}
#endif

void StageController::PlayNextCutscene()
{
    // 暗転が終わる前に次を始めると、前のスキップが次の演出に届く。
    if (m_Outcome != Outcome::Playing || m_Cutscenes.IsPlaying() || m_CutsceneSkip.IsFading()) return;

#if defined(_DEBUG)
    // F1 中はカメラを借りられない。通常演出と勝利の両方を保留する。
    if (IsWaitingForEditorCamera()) return;
#endif
    m_Mechanisms.PlayPendingCutscene(m_Cutscenes);
    const auto& victoryId = m_Mechanisms.GetRequestedVictory();
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (m_Cutscenes.IsPlaying() || victoryId.empty() || !player || !player->IsAlive()) return;

    const auto& clips = GetDefinition().PreparedCutscenes;
    const auto victory = clips.find(victoryId);
    if (victory != clips.end() && m_Cutscenes.Play(victory->second, true))
    {
        m_Outcome = Outcome::Victory;
        return;
    }

    // 勝利条件は成立済み。演出の失敗で毎フレーム再読込しない。
    OutputDebugStringA(("Victory cutscene failed: " + victoryId + "\n").c_str());
    m_Outcome = Outcome::WaitingForConfirm;
}

void StageController::UpdateOutcome(float realDeltaTime)
{
    if (m_Outcome == Outcome::Victory && !m_Cutscenes.IsPlaying())
    {
        m_Outcome = Outcome::WaitingForConfirm;
        return;
    }
    // 確認待ちの間は世界が止まるので、決めポーズの更新だけ続ける。
    if (m_Outcome != Outcome::WaitingForConfirm) return;

    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock())
    {
        player->UpdateVictory(realDeltaTime);
    }
}

// ===== 区域 =====

void StageController::UpdatePlayerArea(Game& game, bool isLightingSnapRequested)
{
    // 編集で設定が変わった時は、漸変せずにすぐ反映する。
    if (const std::optional<StageAreaSelection> selection = ApplyPlayerAreaSettings(game))
    {
        m_AreaRequest = AreaRequest{ selection->LightingSettings, isLightingSnapRequested ? 0.0f : selection->LightingBlendSeconds,
            selection->Environment, isLightingSnapRequested ? 0.0f : selection->EnvironmentBlendSeconds, selection->Weather };
    }
    else if (isLightingSnapRequested)
    {
        const SceneDefinition& definition = GetDefinition();
        m_AreaRequest = AreaRequest{ definition.LightingProfiles.at(definition.DefaultLightingProfileId), 0.0f,
            definition.EnvironmentProfiles.at(definition.DefaultEnvironmentProfileId), 0.0f, definition.DefaultWeather };
    }
}

void StageController::AssignEnemyAreas(Game& game)
{
    for (const EnemyManager::Entry& entry : game.GetEnemies().GetEntries())
    {
        // 召喚待ちの敵は、現れた時の位置で受け取る。
        if (entry.Enemy->IsAreaAssigned() || !entry.Enemy->IsActive()) continue;

        // 空から降ってくる敵も着地点の区域になるよう、真下の地形で選ぶ。
        Vector3 position = entry.Enemy->GetWorldPosition();
        constexpr float kGroundSearchDistance = 100.0f;
        float hitT = 1.0f;
        if (CollisionSystem::GetInstance()->RaycastStage({position, position - Vector3(0.0f, kGroundSearchDistance, 0.0f)}, hitT))
        {
            position.y -= kGroundSearchDistance * hitT;
        }
        // 新しい選択器は、必ずその位置の設定を返す。
        const SceneDefinition& definition = GetDefinition();
        StageAreaController selector;
        const StageAreaSelection selection = *selector.Update(position, definition);
        // 区域の外の敵は制限しない。同じ軌道を使う区域は、まとめて一つの範囲にする。
        std::vector<BoundingBoxAABB> areaBounds;
        if (const std::optional<std::size_t> index = selector.GetCurrentAreaIndex())
        {
            const StageAreaDefinition& own = definition.StageAreas[*index];
            areaBounds.push_back(own.Bounds);
            for (const StageAreaDefinition& area : definition.StageAreas)
            {
                if (!own.RailPathId.empty() && area.RailPathId == own.RailPathId)
                {
                    areaBounds.push_back(area.Bounds);
                }
            }
        }
        const std::optional<std::size_t> index = selector.GetCurrentAreaIndex();
        entry.Enemy->AssignArea(selection.MovementSettings, std::move(areaBounds),
            index ? definition.StageAreas[*index].FlyingEnemyHeight : std::nullopt);
    }
}

// ===== 訓練場 =====

void StageController::UpdateTraining(Game& game, float deltaTime)
{
    const SceneDefinition& definition = GetDefinition();
    if (!definition.Training) return;

    bool isRespawned = false;
    for (const SceneObjectDefinition& object : definition.Objects)
    {
        if (!IsEnemyType(object.Type) || m_DefinitionApplier->FindObject(object.Id)) continue;

        float& waitSeconds = m_RespawnWaitSeconds[object.Id];
        waitSeconds += deltaTime;
        if (waitSeconds < definition.Training->RespawnSeconds) continue;

        m_RespawnWaitSeconds.erase(object.Id);
        std::string error;
        if (m_DefinitionApplier->RespawnEnemy(game, object.Id, error))
        {
            isRespawned = true;
        }
        else
        {
            OutputDebugStringA(("StageController: respawn failed: " + error + "\n").c_str());
        }
    }
    if (isRespawned)
    {
        BindCharacterFeedback();
    }
}

// ===== 細部 =====

#if defined(_DEBUG)
bool StageController::PreviewCutscene(const CutsceneDefinition& definition)
{
    // 撃破演出など、すでに登場した敵を前提にする場合だけ先に出しておく。
    std::vector<std::string> summoned;
    std::vector<std::string> targets;
    for (const auto& event : definition.Events)
    {
        if (event.Type == CutsceneEvent::Kind::SummonEnemies)
        {
            summoned.insert(summoned.end(), event.Targets.begin(), event.Targets.end());
        }
        targets.insert(targets.end(), event.Targets.begin(), event.Targets.end());
    }
    for (const auto& shot : definition.Shots)
    {
        if (shot.Type == CutsceneShot::Kind::Enemy)
        {
            targets.push_back(shot.EnemyId);
        }
    }
    for (const auto& pose : definition.FinalPoses)
    {
        targets.push_back(pose.EnemyId);
    }
    if (definition.WaitForLanding)
    {
        targets.push_back(definition.WaitForLanding->EnemyId);
    }
    for (const auto& id : targets)
    {
        if (id.empty() || std::ranges::find(summoned, id) != summoned.end()) continue;
        const SceneObjectDefinition* object = GetDefinition().FindObject(id);
        if (!object || !object->IsSummoned) continue;
        m_Mechanisms.SummonEnemies({id});
        summoned.push_back(id);
        // 撃破前の戦闘は再現しない。最初の立ち位置を借り、召喚前の上空に残さない。
        for (const CutsceneEvent& pose : definition.Events)
        {
            if (pose.Type != CutsceneEvent::Kind::PlaceCharacter || pose.Targets.empty() || pose.Targets.front() != id) continue;
            const auto enemy = std::dynamic_pointer_cast<EnemyRobotBase>(m_DefinitionApplier->FindObject(id));
            if (!enemy || !enemy->PlaceForPresentation(pose.Position, DirectX::XMConvertToRadians(pose.YawDegrees))) return false;
            break;
        }
    }
    const bool isVictory = CutsceneLoader::IsVictory(GetDefinition(), definition);
    if (!m_Cutscenes.Play(definition, isVictory)) return false;
    if (isVictory)
    {
        m_Outcome = Outcome::Victory;
    }
    return true;
}

bool StageController::ApplyEditorChanges()
{
    if (m_AppliedObjectRevision != m_DefinitionApplier->GetObjectRevision())
    {
        m_AppliedObjectRevision = m_DefinitionApplier->GetObjectRevision();
        // 編集で追加したキャラクターにも、配置時と同じ被弾の反応をつなぐ。
        BindCharacterFeedback();
    }
    if (m_AppliedSettingsRevision == m_DefinitionApplier->GetSettingsRevision()) return false;

    m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
    const SceneDefinition& definition = GetDefinition();
    m_AreaController.Refresh(definition);
    m_Mechanisms.Rebuild(definition);
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        Camera& camera = cameras->GetCamera();
        camera.SetPerspective(camera.GetFieldOfView(), definition.NearPlane, definition.FarPlane);
    }
    return true;
}
#endif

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
        character->SetHitListener(CombatFeedback::OnHit);
    }
}

std::optional<StageAreaSelection> StageController::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() || !cameras ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get()) return std::nullopt;
    const bool isGrounded = player->GetMovement().IsGrounded();
    if (std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetWorldPosition(), GetDefinition(), isGrounded))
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
