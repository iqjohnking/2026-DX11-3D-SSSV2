#include "Scene/Stage/GameplayStage.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <Windows.h>

#include "Camera/CameraManager.h"

#include "Core/Game.h"
#include "Core/HitStop.h"

#include "Collision/CollisionSystem.h"
#include "Collision/HeightfieldCollider.h"
#include "Collision/HitInfo.h"

#include "Graphics/Particles/ParticleEffectPresets.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/ObjectManager.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"

using DirectX::SimpleMath::Vector3;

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

    if (m_Definition.Wind && !ParticleEffectPresets::Preload(m_Definition.Wind->Effect, cancelled, error))
    {
        error = "Level.wind.effect: " + error;
        return false;
    }
    for (const StageDoorDefinition& door : m_Definition.Doors)
    {
        if (!StageDoor::PreloadResources(door, cancelled, error)) return false;
    }
    m_GroundIndicatorTexture = PlayerGroundIndicator::LoadCircleTexture(error);
    return m_GroundIndicatorTexture && !cancelled.load();
}

bool GameplayStage::Initialize(Game& game, std::string& error)
{
    if (m_IsFileLoadPending && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;

    if (!m_GroundIndicatorTexture)
    {
        error = "GameplayStage: ground indicator texture is not loaded.";
        return false;
    }

    m_AreaController.Reset();
    m_IsParticleGroundQueryReady = false;
    m_Cutscenes.Stop();
    m_PendingCutscenes.clear();
    m_DefinitionApplier = &game.GetSceneDefinitionApplier();
    if (!m_DefinitionApplier->CreateObjects(game, m_Definition, m_GroundIndicatorTexture, error)) return false;
    m_GroundIndicatorTexture.reset();
    BindHitFeedback();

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
    if (!StartWind(error)) return false;

    m_Locks.clear();
    for (const StageLockDefinition& lock : definition.Locks)
    {
        m_Locks.push_back({lock, false});
    }
    m_Doors.clear();
    m_Doors.resize(definition.Doors.size());
    for (std::size_t index = 0; index < definition.Doors.size(); ++index)
    {
        if (!m_Doors[index].Initialize(definition.Doors[index], error)) return false;
    }
    m_StageCutscenes.clear();
    for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
    {
        m_StageCutscenes.push_back(std::make_unique<StageCutscene>(cutscene, [this](const std::string& lockId) { Unlock(lockId); }));
    }
    const std::optional<StageAreaSelection> selection = ApplyPlayerAreaSettings(game);
    m_LightingRequest = LightingRequest{
        selection ? selection->LightingSettings : definition.GetResolvedLighting(definition.DefaultLightingProfileId), 0.0f };
    return true;
}

void GameplayStage::Update(Game& game, float deltaTime)
{
    if (!IsGameplayActive() || !m_DefinitionApplier) return;

    UpdateGameplay(game);
    // このフレームで演出が始まったら、扉は UpdatePresentation で進める。
    if (IsGameplayActive() && !game.IsPaused())
    {
        UpdateDoors(deltaTime);
    }
}

void GameplayStage::UpdateGameplay(Game& game)
{
    // 地形は Initialize の後で世界に入るため、最初の更新で高度場を渡す。
    if (!m_IsParticleGroundQueryReady)
    {
        UpdateParticleGroundQuery(game);
    }
    // 発射元は玩家の足元。各粒子の高さは followGround の層なら地面に合わせる。
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock(); m_WindEmitter && player)
    {
        const DirectX::SimpleMath::Vector3& position = player->GetTransform().GetPosition();
        m_WindEmitter->SetPosition(position);
        const bool isEnabled = GetDefinition().VisualEffects.IsWindParticlesEnabled;
        if (isEnabled && !m_WindEmitter->IsEmissionEnabled())
        {
            m_WindEmitter->Play(position);
        }
        else if (!isEnabled && m_WindEmitter->IsEmissionEnabled())
        {
            m_WindEmitter->Stop();
            m_WindEmitter->ClearParticles();
        }
    }

    // 編集停止中も Area 設定を反映するが、クリア条件は進めない。
#if defined(_DEBUG)
    if (!game.IsPaused())
#endif
    {
        if (m_FlowController.ProcessConditions(*m_DefinitionApplier, m_Cutscenes)) return;
    }

    bool isLightingSnapRequested = false;
#if defined(_DEBUG)
    // 編集で増えた地形は次フレームの ApplyPendingObjects で衝突に入るため、高度場は次の更新の頭で作り直す。
    if (m_AppliedObjectRevision != m_DefinitionApplier->GetObjectRevision())
    {
        m_AppliedObjectRevision = m_DefinitionApplier->GetObjectRevision();
        m_IsParticleGroundQueryReady = false;
        // 編集で追加したキャラクターにも、配置時と同じ被弾の反応をつなぐ。
        BindHitFeedback();
    }
    if (m_AppliedSettingsRevision != m_DefinitionApplier->GetSettingsRevision())
    {
        m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
        m_AreaController.Reset();
        const SceneDefinition& definition = GetDefinition();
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
        m_LightingRequest = LightingRequest{ selection->LightingSettings, isLightingSnapRequested ? 0.0f : selection->LightingBlendSeconds };
    }
    else if (isLightingSnapRequested)
    {
        const SceneDefinition& definition = GetDefinition();
        m_LightingRequest = LightingRequest{ definition.GetResolvedLighting(definition.DefaultLightingProfileId), 0.0f };
    }
    if (!game.IsPaused())
    {
        UpdateLocks();
        PlayPendingCutscene();
    }
}

void GameplayStage::UpdatePresentation(float realDeltaTime)
{
    // 扉の演出は完了すれば遊びに戻るだけなので、完了を受け取るのは勝利の流れだけ。
    const CutsceneBase* finishedCutscene = m_Cutscenes.Update(realDeltaTime);
    m_FlowController.UpdatePresentation(realDeltaTime, finishedCutscene);
    UpdateDoors(realDeltaTime);
    // 演出が開いたロックで次の演出が待っていれば、遊びへ戻さずに続けて再生する。
    if (m_FlowController.IsGameplayActive())
    {
        PlayPendingCutscene();
    }
}

void GameplayStage::UpdateLocks()
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player || !player->IsActive() || !player->IsAlive() || !m_DefinitionApplier) return;

    for (const LockState& lock : m_Locks)
    {
        if (lock.IsUnlocked || lock.Definition.Type != StageLockDefinition::Condition::DefeatEnemies) continue;

        // 敵は撃破演出の後で世界から外れる。見つからなくなった時点を倒したとみなす。
        const std::vector<std::string>& enemyIds = lock.Definition.EnemyIds;
        const bool isDefeated = std::none_of(enemyIds.begin(), enemyIds.end(),
            [this](const std::string& id) { return m_DefinitionApplier->FindObject(id) != nullptr; });
        if (isDefeated)
        {
            // Unlock は m_Locks の要素を書き換えるだけで、配列は変えない。
            Unlock(lock.Definition.Id);
        }
    }
}

void GameplayStage::Unlock(const std::string& lockId)
{
    const auto found = std::find_if(m_Locks.begin(), m_Locks.end(),
        [&lockId](const LockState& lock) { return lock.Definition.Id == lockId; });
    if (found == m_Locks.end() || found->IsUnlocked) return;

    found->IsUnlocked = true;
    for (StageDoor& door : m_Doors)
    {
        if (door.GetDefinition().LockId == lockId && m_DefinitionApplier)
        {
            door.Open(m_DefinitionApplier->FindObject(door.GetDefinition().ObjectId));
        }
    }
    for (const std::unique_ptr<StageCutscene>& cutscene : m_StageCutscenes)
    {
        if (cutscene->GetDefinition().LockId == lockId)
        {
            m_PendingCutscenes.push_back(cutscene.get());
        }
    }
}

void GameplayStage::PlayPendingCutscene()
{
    if (m_PendingCutscenes.empty() || m_Cutscenes.IsPlaying()) return;

    // 開始に失敗したら、次のフレームで再試行する。
    if (m_Cutscenes.Play(*m_PendingCutscenes.front()))
    {
        m_PendingCutscenes.pop_front();
    }
}

void GameplayStage::UpdateDoors(float deltaTime)
{
    for (StageDoor& door : m_Doors)
    {
        door.Update(deltaTime);
    }
}

void GameplayStage::SkipCutscene()
{
    if (!m_Cutscenes.CanSkip()) return;

    const CutsceneBase* skippedCutscene = m_Cutscenes.Skip();
    // 飛ばした演出が開いた扉も、開き切った状態にする。
    for (StageDoor& door : m_Doors)
    {
        door.Finish();
    }
    m_FlowController.UpdatePresentation(0.0f, skippedCutscene);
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

void GameplayStage::BindHitFeedback()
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

bool GameplayStage::StartWind(std::string& error)
{
    m_WindEmitter.reset();
    const std::optional<StageWindSettings>& wind = GetDefinition().Wind;
    if (!wind) return true;

    ParticleEffectData data;
    if (!ParticleEffectPresets::Load(wind->Effect, data, error))
    {
        error = "Level.wind.effect: " + error;
        return false;
    }
    if (!data.IsLooping)
    {
        error = "Level.wind.effect \"" + wind->Effect + "\" must be a looping effect.";
        return false;
    }
    std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
    if (!emitter->Initialize(data, error))
    {
        error = "Level.wind.effect: " + error;
        return false;
    }
    const float radians = DirectX::XMConvertToRadians(wind->DirectionDegrees);
    emitter->SetDirection(DirectX::SimpleMath::Vector3(std::cos(radians), 0.0f, std::sin(radians)));
    if (GetDefinition().VisualEffects.IsWindParticlesEnabled)
    {
        const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
        emitter->Play(player ? player->GetTransform().GetPosition() : DirectX::SimpleMath::Vector3::Zero);
    }
    m_WindEmitter = std::move(emitter);
    return true;
}

void GameplayStage::UpdateParticleGroundQuery(Game& game)
{
    m_IsParticleGroundQueryReady = true;
    const std::shared_ptr<ParticleManager> particles = ParticleManager::GetInstance();
    if (!particles) return;

    // shortcut: 高度場の地形だけを見る。平面・足場の上でも追従させたくなったら EnvironmentSurfaceQuery へ広げる。
    // 高度場は格子を共有しているので写しても軽い。地形を編集したら配置の番号が変わり、ここが呼び直される。
    std::vector<HeightfieldCollider> fields;
    for (const Collider& collider : game.GetCollisionSystem().CollectStageCollision().Terrain)
    {
        if (collider.type == ColliderType::Heightfield) fields.push_back(collider.heightfield);
    }
    if (fields.empty())
    {
        particles->SetGroundHeightQuery(nullptr);
        return;
    }
    particles->SetGroundHeightQuery([fields = std::move(fields)](float x, float z) -> std::optional<float>
    {
        std::optional<float> highest;
        for (const HeightfieldCollider& field : fields)
        {
            float height = 0.0f;
            DirectX::SimpleMath::Vector3 normal;
            if (FindHeightfieldSurface(field, DirectX::SimpleMath::Vector3(x, 0.0f, z), height, normal) && (!highest || height > *highest))
            {
                highest = height;
            }
        }
        return highest;
    });
}

std::optional<StageAreaSelection> GameplayStage::ApplyPlayerAreaSettings(Game& game)
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsActive() || !cameras ||
        game.GetObjectManager().FindObject(player->GetId()) != player.get()) return std::nullopt;
    if (std::optional<StageAreaSelection> selection = m_AreaController.Update(player->GetTransform().GetPosition(), GetDefinition()))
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
