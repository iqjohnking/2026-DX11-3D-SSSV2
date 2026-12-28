#include "Cutscene/CutsceneSystem.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>

#include <Windows.h>

#include "Audio/SoundManager.h"

#include "Camera/CameraManager.h"

#include "Core/Game.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Character/EnemyManager.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/VictoryAnimationSettings.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/StageMechanismController.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    float SmoothStep(float progress)
    {
        return progress * progress * (3.0f - 2.0f * progress);
    }

    // 開始からの経過を 0〜1 にする。0 秒は切り替え。
    float Progress(float time, float start, float seconds)
    {
        return seconds <= 0.0f ? 1.0f : std::clamp((time - start) / seconds, 0.0f, 1.0f);
    }
}

// ===== 準備 =====

CutsceneSystem::CutsceneSystem() = default;

CutsceneSystem::~CutsceneSystem()
{
    Stop();
}

void CutsceneSystem::Initialize(Game& game, const SceneDefinitionApplier& objects, StageMechanismController* mechanisms)
{
    Stop();
    m_Game = &game;
    m_Objects = &objects;
    m_Mechanisms = mechanisms;
}

// ===== 開始 =====

bool CutsceneSystem::Play(const CutsceneDefinition& definition, bool isVictory)
{
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    const std::shared_ptr<PlayableCharacterBase> player = m_Objects ? m_Objects->GetPlayer() : nullptr;
    if (m_IsPlaying) return false;
#if defined(_DEBUG)
    m_PlaybackError.clear();
#endif
    if (!m_Game || !player || !cameras)
    {
        std::string missing = "game";
        if (!player)
        {
            missing = "player";
        }
        else if (!cameras)
        {
            missing = "camera manager";
        }
        ReportPlaybackError(definition.Id + ": missing " + missing);
        return false;
    }
    // 途中で対象が見つからず半分だけ動いた状態を残さないよう、始める前に全部確かめる。
    if (!CanFireEvents(definition, *player)) return false;

    for (const CutsceneShot& shot : definition.Shots)
    {
        if (shot.Type == CutsceneShot::Kind::Enemy && !m_Game->GetEnemies().Find(shot.EnemyId))
        {
            ReportPlaybackError(definition.Id + " at " + std::to_string(shot.Start) + "s: missing camera target #" + shot.EnemyId);
            return false;
        }
    }

    // 前の演出が残した結果（勝利のカメラなど）を片付けてから始める。
    Stop();
    if (!LoadEffects(definition)) return false;
    if (!cameras->BeginCutscene())
    {
        ReportPlaybackError(definition.Id + ": gameplay camera is unavailable or already in use.");
        m_Effects.clear();
        return false;
    }

    m_GameplayView = {cameras->GetCamera().GetPosition(), cameras->GetCamera().GetTarget(), cameras->GetCamera().GetFieldOfView(), 0.0f};
    m_PlayerWorld = player->GetWorldMatrix();
    m_Definition = definition;
    // 編集中の下書きは並んでいないことがある。
    SortByStart(*m_Definition);
    m_ReturnViews.assign(m_Definition->Shots.size(), std::nullopt);
    // 倒れて消える敵もいるので、基準は始めた時に写しておく。
    m_ShotWorlds.clear();
    for (const CutsceneShot& shot : m_Definition->Shots)
    {
        const std::shared_ptr<EnemyRobotBase> enemy = (shot.Type == CutsceneShot::Kind::Enemy) ? m_Game->GetEnemies().Find(shot.EnemyId) : nullptr;
        m_ShotWorlds.push_back(enemy ? enemy->GetWorldMatrix() : DirectX::SimpleMath::Matrix::Identity);
    }
    m_IsVictory = isVictory;
    m_IsPlaying = true;
    m_LandingWaitSeconds = 0.0f;
    m_Time = 0.0f;
    m_NextEvent = 0;
    m_BannerName.clear();
    m_BlurSeconds = 0.0f;
    m_WorldSpeed = 1.0f;
    m_IsVictoryShown = false;
    m_Game->GetBullets().Clear();
    m_WasCombatEnabled = m_Game->GetEnemies().IsCombatEnabled();
    m_Game->GetEnemies().SetCombatEnabled(false);
    m_IsMusicClock = !definition.Music.empty() && m_Music.Play(definition.Music);

    // 時刻 0 の出来事が起こせなければ、この演出は始めない。
    const std::vector<CutsceneEvent>& events = m_Definition->Events;
    for (; m_NextEvent < events.size() && events[m_NextEvent].Start <= 0.0f; ++m_NextEvent)
    {
        if (FireEvent(events[m_NextEvent])) continue;

        ReportEventFailure(definition, events[m_NextEvent]);
        Stop();
        return false;
    }
    Apply(0.0f);
    return true;
}

// ===== 毎フレーム =====

bool CutsceneSystem::Update(float realDeltaTime)
{
    if (!m_IsPlaying) return false;

    // 曲があれば曲の再生位置を時計にし、拍に合わせた時刻表がずれないようにする。
    m_Time = m_IsMusicClock ? std::max(m_Time, m_Music.GetPlayedSeconds()) : m_Time + realDeltaTime;
    const std::vector<CutsceneEvent>& events = m_Definition->Events;
    const auto fireThrough = [&](float end)
    {
        for (; m_NextEvent < events.size() && events[m_NextEvent].Start <= end; ++m_NextEvent)
        {
            if (!FireEvent(events[m_NextEvent]))
            {
                ReportEventFailure(*m_Definition, events[m_NextEvent]);
            }
        }
    };
    const auto& wait = m_Definition->WaitForLanding;
    if (wait && m_Time >= wait->Start)
    {
        m_Time = wait->Start;
        fireThrough(m_Time);
        if (!ResolveLanding(realDeltaTime, false))
        {
            Apply(m_Time);
            return false;
        }
        m_Time = wait->Resume;
        m_Definition->WaitForLanding.reset();
    }
    fireThrough(m_Time);
    if (m_Time >= m_Definition->DurationSeconds)
    {
        ApplyFinalPoses(*m_Definition);
    }
    Apply(std::min(m_Time, m_Definition->DurationSeconds));
    if (m_Time < m_Definition->DurationSeconds) return false;

    Finish();
    return true;
}

bool CutsceneSystem::ResolveLanding(float realDeltaTime, bool isSkipping)
{
    const auto& wait = *m_Definition->WaitForLanding;
    std::shared_ptr<CharacterBase> actor;
    if (wait.EnemyId.empty())
    {
        actor = m_Objects->GetPlayer();
    }
    else
    {
        actor = m_Game->GetEnemies().Find(wait.EnemyId);
    }
    const auto landingError = [&](const char* reason)
    {
        const std::string actorName = wait.EnemyId.empty() ? "Player" : "#" + wait.EnemyId;
        ReportPlaybackError(m_Definition->Id + " at " + std::to_string(wait.Start) + "s: Landing " + actorName + " " + reason);
    };
    if (!actor || actor->IsDestroyRequested() || !actor->IsAlive())
    {
        landingError("target unavailable.");
        return true;
    }
    // 初回の接地では着地通知が出ないため、移動後の接地状態を見る。
    if (actor->GetMovement().IsGrounded()) return true;
    m_LandingWaitSeconds += realDeltaTime;
    if (!isSkipping && m_LandingWaitSeconds < wait.TimeoutSeconds) return false;

    if (!isSkipping)
    {
        landingError("timed out. Using fallback pose.");
    }
    CutsceneEvent place;
    place.Type = CutsceneEvent::Kind::PlaceCharacter;
    if (!wait.Fallback) return true;
    place.Position = wait.Fallback->Position;
    place.YawDegrees = wait.Fallback->YawDegrees;
    if (!wait.EnemyId.empty())
    {
        place.Targets.push_back(wait.EnemyId);
    }
    if (!FireEvent(place) || !actor->GetMovement().IsGrounded())
    {
        landingError("fallback is not on walkable ground.");
    }
    return true;
}

void CutsceneSystem::SetSkipFade(float remaining)
{
    m_Music.SetFade(remaining);
    for (AudioSource& sound : m_Sounds)
    {
        sound.SetFade(remaining);
    }
}

// ===== 終了 =====

bool CutsceneSystem::Skip()
{
    if (!CanSkip()) return false;

    const std::vector<CutsceneEvent>& events = m_Definition->Events;
    const std::shared_ptr<PlayableCharacterBase> player = m_Objects->GetPlayer();
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        const CutsceneEvent& event = events[index];
        auto& wait = m_Definition->WaitForLanding;
        if (wait && event.Start > wait->Start)
        {
            ResolveLanding(0.0f, true);
            wait.reset();
        }
        const bool isPending = index >= m_NextEvent;
        switch (event.Type)
        {
        case CutsceneEvent::Kind::OpenDoor:
        case CutsceneEvent::Kind::CloseDoor:
            if (isPending && !FireEvent(event))
            {
                ReportEventFailure(*m_Definition, event);
            }
            break;
        case CutsceneEvent::Kind::PlayerVictory:
            if (isPending && !FireEvent(event))
            {
                ReportEventFailure(*m_Definition, event);
            }
            if (player) player->FinishVictory();
            break;
        case CutsceneEvent::Kind::BgmDucking:
        case CutsceneEvent::Kind::ChangeBgm:
        case CutsceneEvent::Kind::PlaceCharacter:
        case CutsceneEvent::Kind::ShowVictory:
            if (isPending && !FireEvent(event))
            {
                ReportEventFailure(*m_Definition, event);
            }
            break;
        case CutsceneEvent::Kind::ExplodeEnemies:
            // 飛ばした後に爆発の音と粒子を残さず、消えた結果だけにする。
            for (const std::string& id : event.Targets)
            {
                if (const std::shared_ptr<EnemyRobotBase> enemy = m_Game->GetEnemies().Find(id))
                {
                    m_Game->GetEnemies().Remove(*enemy);
                }
            }
            break;
        case CutsceneEvent::Kind::PlaySound:
        case CutsceneEvent::Kind::ShowBanner:
        case CutsceneEvent::Kind::CameraShake:
        case CutsceneEvent::Kind::EnemyAnimation:
        case CutsceneEvent::Kind::RadialBlur:
        case CutsceneEvent::Kind::WorldSpeed:
        case CutsceneEvent::Kind::PlayerAction:
        case CutsceneEvent::Kind::PlayEffect:
            break;
        case CutsceneEvent::Kind::SummonEnemies:
            // まだ現れていない敵だけが現れる。
            if (isPending)
            {
                m_Mechanisms->SummonEnemies(event.Targets);
            }
            break;
        }
    }
    if (m_Definition->WaitForLanding)
    {
        ResolveLanding(0.0f, true);
        m_Definition->WaitForLanding.reset();
    }
    m_NextEvent = events.size();
    // 一度きりの音は飛ばした所で終わる。
    m_Music.Stop();
    m_Sounds.clear();
    m_Time = m_Definition->DurationSeconds;
    if (const auto cameras = CameraManager::GetInstance())
    {
        cameras->ClearHitShake();
    }
    ApplyFinalPoses(*m_Definition);
    Apply(m_Time);
    Finish();
    return true;
}

void CutsceneSystem::Stop()
{
    if (m_IsPlaying || m_Definition) Restore();
    m_IsPlaying = false;
    m_Definition.reset();
    m_Sounds.clear();
    m_Effects.clear();
    m_IsVictoryShown = false;
}

// ===== 細部 =====

void CutsceneSystem::ReportEventFailure(const CutsceneDefinition& definition, const CutsceneEvent& event)
{
    std::string message = definition.Id + " at " + std::to_string(event.Start) + "s: " + event.GetTypeName();
    using Kind = CutsceneEvent::Kind;
    if (event.Type == Kind::PlayerAction || event.Type == Kind::PlayerVictory || (event.Type == Kind::PlaceCharacter && event.Targets.empty()))
    {
        message += " (Player)";
    }
    for (const auto& id : event.Targets)
    {
        message += " #" + id;
    }
    ReportPlaybackError(message + " " + event.Name + " failed.");
}

void CutsceneSystem::ReportPlaybackError(std::string message)
{
    OutputDebugStringA((message + "\n").c_str());
#if defined(_DEBUG)
    // 最初の失敗はプレビュー後のステージにも引き継ぐ。
    if (m_PlaybackError.empty())
    {
        m_PlaybackError = std::move(message);
    }
#endif
}

bool CutsceneSystem::CanFireEvents(const CutsceneDefinition& definition, const PlayableCharacterBase& player)
{
    const auto findEnemy = [this](const std::string& id) { return m_Game->GetEnemies().Find(id); };
    const auto& wait = definition.WaitForLanding;
    if (wait && !wait->EnemyId.empty() && !findEnemy(wait->EnemyId))
    {
        ReportPlaybackError(definition.Id + " at " + std::to_string(wait->Start) + "s: missing landing target #" + wait->EnemyId);
        return false;
    }
    for (const auto& pose : definition.FinalPoses)
    {
        if (!pose.EnemyId.empty() && !findEnemy(pose.EnemyId))
        {
            ReportPlaybackError(definition.Id + " at end: missing final pose target #" + pose.EnemyId);
            return false;
        }
    }
    const auto isSummonedBefore = [&definition](const std::string& id, const CutsceneEvent& animationEvent)
    {
        for (const CutsceneEvent& event : definition.Events)
        {
            if (&event == &animationEvent) break;
            if (event.Type != CutsceneEvent::Kind::SummonEnemies) continue;
            if (std::ranges::find(event.Targets, id) != event.Targets.end()) return true;
        }
        return false;
    };
    const auto isExploding = [&definition](const std::string& id)
    {
        return std::ranges::any_of(definition.Events, [&id](const CutsceneEvent& event)
        {
            return event.Type == CutsceneEvent::Kind::ExplodeEnemies && std::ranges::find(event.Targets, id) != event.Targets.end();
        });
    };
    for (const CutsceneEvent& event : definition.Events)
    {
        bool canFire = true;
        switch (event.Type)
        {
        case CutsceneEvent::Kind::OpenDoor:
        case CutsceneEvent::Kind::CloseDoor:
            canFire = m_Mechanisms && m_Mechanisms->CanMoveDoor(event.Name);
            break;
        case CutsceneEvent::Kind::SummonEnemies:
            canFire = m_Mechanisms && m_Mechanisms->CanSummonEnemies(event.Targets);
            break;
        case CutsceneEvent::Kind::EnemyAnimation:
        {
            const std::optional<EnemyRobotAnimationState> animation = FindEnemyRobotAnimationState(event.Name);
            canFire = animation && std::ranges::all_of(event.Targets, [&](const std::string& id)
            {
                const std::shared_ptr<EnemyRobotBase> enemy = findEnemy(id);
                // 倒れた敵は死亡動作を置き換えられると自分では消えないので、演出が最後に消す。
                if (!enemy || !enemy->CanPlayPresentationAnimation(*animation)) return false;
                if (enemy->IsAlive() || isExploding(id)) return true;
                return enemy->GetHealth() > 0 && isSummonedBefore(id, event);
            });
            break;
        }
        case CutsceneEvent::Kind::PlaceCharacter:
        case CutsceneEvent::Kind::ExplodeEnemies:
            canFire = std::ranges::all_of(event.Targets, [&findEnemy](const std::string& id) { return findEnemy(id) != nullptr; });
            break;
        case CutsceneEvent::Kind::PlayerVictory:
            canFire = player.CanBeginVictory({event.Name, event.Value, event.Speed});
            break;
        case CutsceneEvent::Kind::PlayerAction:
            canFire = player.CanPlayPresentationAction(event.Name);
            break;
        // 対象を持たないか、読み込みの検査で確かめてある。
        case CutsceneEvent::Kind::PlaySound:
        case CutsceneEvent::Kind::BgmDucking:
        case CutsceneEvent::Kind::ShowBanner:
        case CutsceneEvent::Kind::CameraShake:
        case CutsceneEvent::Kind::ChangeBgm:
        case CutsceneEvent::Kind::RadialBlur:
        case CutsceneEvent::Kind::WorldSpeed:
        case CutsceneEvent::Kind::PlayEffect:
        case CutsceneEvent::Kind::ShowVictory:
            break;
        }
        if (canFire) continue;

        ReportEventFailure(definition, event);
        return false;
    }
    return true;
}

bool CutsceneSystem::LoadEffects(const CutsceneDefinition& definition)
{
    for (const CutsceneEvent& event : definition.Events)
    {
        if (event.Type != CutsceneEvent::Kind::PlayEffect || m_Effects.contains(event.Name)) continue;

        std::string error;
        std::unique_ptr<ParticleEffect> effect = ParticleEffectLoader::Create(event.Name, error);
        if (!effect)
        {
            ReportPlaybackError(definition.Id + " at " + std::to_string(event.Start) + "s: effect " + event.Name + " failed. " + error);
            m_Effects.clear();
            return false;
        }
        m_Effects.emplace(event.Name, std::move(effect));
    }
    return true;
}

CutsceneSystem::View CutsceneSystem::EvaluateCamera(std::size_t count, float time, const Vector3& playerPosition) const
{
    if (count == 0) return m_GameplayView;

    const CutsceneShot& shot = m_Definition->Shots[count - 1];
    // 補間の両端で同じフレームの位置を使い、移動中も主役を追う。
    const View from = EvaluateCamera(count - 1, shot.Start, playerPosition);
    View to = m_ReturnViews[count - 1].value_or(m_GameplayView);
    if (shot.Type == CutsceneShot::Kind::View)
    {
        to.Position = shot.Position;
        to.Target = shot.Target;
    }
    else if (shot.Type == CutsceneShot::Kind::FollowPlayer)
    {
        to.Position = playerPosition + shot.Position;
        to.Target = playerPosition + shot.Target;
    }
    else if (shot.Type == CutsceneShot::Kind::Player || shot.Type == CutsceneShot::Kind::Enemy)
    {
        const DirectX::SimpleMath::Matrix& world = (shot.Type == CutsceneShot::Kind::Player) ? m_PlayerWorld : m_ShotWorlds[count - 1];
        to.Position = Vector3::Transform(shot.Position, world);
        to.Target = Vector3::Transform(shot.Target, world);
    }
    if (shot.Type != CutsceneShot::Kind::Gameplay)
    {
        if (shot.FovDegrees) to.Fov = DirectX::XMConvertToRadians(*shot.FovDegrees);
        to.Roll = DirectX::XMConvertToRadians(shot.RollDegrees);
    }
    const float blend = SmoothStep(Progress(time, shot.Start, shot.BlendSeconds));
    Vector3 position = Vector3::Lerp(from.Position, to.Position, blend);
    if (shot.IsBehindPlayer)
    {
        // 背後へ回る時は直線だと主役を突き抜けるので、開始時の主役を中心に水平角・距離・高さを補間して近い側から回り込む。
        const Vector3 pivot = m_PlayerWorld.Translation();
        const Vector3 start = from.Position - pivot;
        const Vector3 end = to.Position - pivot;
        const float startYaw = std::atan2(start.x, start.z);
        const float yaw = startYaw + std::remainder(std::atan2(end.x, end.z) - startYaw, DirectX::XM_2PI) * blend;
        const float radius = std::lerp(std::hypot(start.x, start.z), std::hypot(end.x, end.z), blend);
        position = pivot + Vector3{std::sin(yaw) * radius, std::lerp(start.y, end.y, blend), std::cos(yaw) * radius};
    }
    return {position, Vector3::Lerp(from.Target, to.Target, blend),
        std::lerp(from.Fov, to.Fov, blend), std::lerp(from.Roll, to.Roll, blend)};
}

float CutsceneSystem::EvaluateOverlay(std::size_t count, float time) const
{
    if (count == 0) return 0.0f;

    const CutsceneFade& fade = m_Definition->Fades[count - 1];
    const float from = EvaluateOverlay(count - 1, fade.Start);
    return from + (fade.Alpha - from) * Progress(time, fade.Start, fade.Seconds);
}

void CutsceneSystem::Apply(float time)
{
    const auto started = [time](const auto& item) { return item.Start <= time; };
    const std::vector<CutsceneShot>& shots = m_Definition->Shots;
    const std::size_t shotCount = static_cast<std::size_t>(std::count_if(shots.begin(), shots.end(), started));
    const std::vector<CutsceneFade>& fades = m_Definition->Fades;
    m_OverlayAlpha = EvaluateOverlay(static_cast<std::size_t>(std::count_if(fades.begin(), fades.end(), started)), time);
    // 出した瞬間が最も強く、急に引いていく。
    const float blurRemaining = 1.0f - Progress(time, m_BlurStart, m_BlurSeconds);
    s_BlurStrength = (m_BlurSeconds > 0.0f) ? m_BlurPeak * blurRemaining * blurRemaining : 0.0f;

    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras) return;

    const std::shared_ptr<PlayableCharacterBase> player = m_Objects->GetPlayer();
    const Vector3 playerPosition = player ? player->GetWorldPosition() : m_PlayerWorld.Translation();

    // 通常の追従へ戻る構図は、始まった時点の主役の位置と直前の向きで、演出前の位置へ回り込まない到達点を一度だけ決める。
    if (shotCount > 0 && shots[shotCount - 1].Type == CutsceneShot::Kind::Gameplay && !m_ReturnViews[shotCount - 1])
    {
        View from = EvaluateCamera(shotCount - 1, shots[shotCount - 1].Start, playerPosition);
        View to = m_GameplayView;
        if (shots[shotCount - 1].IsBehindPlayer && player)
        {
            // 追従カメラの回正と同じ角度（役者の向き + 180 度）で、主役の前方を見る視線を渡す。
            const float yaw = player->GetWorldRotation().y + DirectX::XM_PI;
            const Vector3 look{std::sin(yaw), 0.0f, std::cos(yaw)};
            from.Position = playerPosition - look * 2.0f;
            from.Target = playerPosition + look * 3.0f;
        }
        if (const std::optional<Camera> placed = cameras->PlaceGameplayCamera(from.Position, from.Target))
        {
            to.Position = placed->GetPosition();
            to.Target = placed->GetTarget();
        }
        m_ReturnViews[shotCount - 1] = to;
    }
    const View view = EvaluateCamera(shotCount, time, playerPosition);
    Camera& camera = cameras->GetCamera();
    camera.SetPerspective(view.Fov, camera.GetNearPlane(), camera.GetFarPlane());
    camera.SetRoll(view.Roll);
    // 移る途中で注視方向が退化した場合は、前の向きを保つ。
    if (!camera.SetView(view.Position, view.Target))
    {
        camera.SetView(view.Position, view.Position + camera.GetTarget() - camera.GetPosition());
    }
}

bool CutsceneSystem::FireEvent(const CutsceneEvent& event)
{
    switch (event.Type)
    {
    case CutsceneEvent::Kind::OpenDoor:
        return m_Mechanisms->OpenDoor(event.Name);
    case CutsceneEvent::Kind::CloseDoor:
        return m_Mechanisms->CloseDoor(event.Name);
    case CutsceneEvent::Kind::SummonEnemies:
        m_Mechanisms->SummonEnemies(event.Targets);
        return true;
    case CutsceneEvent::Kind::PlayerVictory:
    {
        const std::shared_ptr<PlayableCharacterBase> player = m_Objects->GetPlayer();
        return player && player->BeginVictory({event.Name, event.Value, event.Speed});
    }
    case CutsceneEvent::Kind::PlaySound:
        return m_Sounds.emplace_back().Play(event.Name);
    case CutsceneEvent::Kind::BgmDucking:
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->SetBgmDucking(event.Value);
            m_IsBgmDucked = true;
            return true;
        }
        return false;
    case CutsceneEvent::Kind::ShowBanner:
        // 次の字卡が前の字卡を置き換える。演出が終われば消える。
        m_BannerName = event.Name;
        m_BannerStart = event.Start;
        return true;
    case CutsceneEvent::Kind::CameraShake:
        // 着地などの縦の衝撃に使うので、上下に揺らす。
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            cameras->StartDirectionalShake(Vector3::Up, event.Value, event.Seconds, event.Cycles);
            return true;
        }
        return false;
    case CutsceneEvent::Kind::EnemyAnimation:
    {
        const std::optional<EnemyRobotAnimationState> animation = FindEnemyRobotAnimationState(event.Name);
        bool isPlayed = animation.has_value();
        for (const std::string& id : event.Targets)
        {
            // 一体が動けなくても、残りは動かす。
            const std::shared_ptr<EnemyRobotBase> enemy = m_Game->GetEnemies().Find(id);
            if (!animation || !enemy || !enemy->PlayPresentationAnimation(*animation))
            {
                if (event.Targets.size() > 1)
                {
                    ReportPlaybackError(m_Definition->Id + " at " + std::to_string(event.Start) + "s: #" + id + " " + event.Name + " failed.");
                }
                isPlayed = false;
            }
        }
        return isPlayed;
    }
    case CutsceneEvent::Kind::RadialBlur:
        m_BlurStart = event.Start;
        m_BlurSeconds = event.Seconds;
        m_BlurPeak = event.Value;
        return true;
    case CutsceneEvent::Kind::ChangeBgm:
    {
        // 演出の曲や音量の調整とは別に、場面の BGM を差し替える。演出が終わっても戻さない。
        std::string error;
        return m_Game->PlayBackgroundMusic(event.Name, error);
    }
    case CutsceneEvent::Kind::WorldSpeed:
        m_WorldSpeed = event.Value;
        return true;
    case CutsceneEvent::Kind::PlaceCharacter:
    {
        const float yaw = DirectX::XMConvertToRadians(event.YawDegrees);
        if (event.Targets.empty())
        {
            const std::shared_ptr<PlayableCharacterBase> player = m_Objects->GetPlayer();
            return player && player->PlaceForPresentation(event.Position, yaw);
        }
        const std::shared_ptr<EnemyRobotBase> enemy = m_Game->GetEnemies().Find(event.Targets.front());
        return enemy && enemy->PlaceForPresentation(event.Position, yaw);
    }
    case CutsceneEvent::Kind::PlayerAction:
    {
        const std::shared_ptr<PlayableCharacterBase> player = m_Objects->GetPlayer();
        return player && player->PlayPresentationAction(event.Name, event.Seconds);
    }
    case CutsceneEvent::Kind::PlayEffect:
    {
        const auto effect = m_Effects.find(event.Name);
        if (effect == m_Effects.end()) return false;

        effect->second->EmitAt(event.Position);
        return true;
    }
    case CutsceneEvent::Kind::ExplodeEnemies:
    {
        bool isExploded = true;
        for (const std::string& id : event.Targets)
        {
            if (const std::shared_ptr<EnemyRobotBase> enemy = m_Game->GetEnemies().Find(id))
            {
                enemy->Explode();
            }
            else
            {
                isExploded = false;
            }
        }
        return isExploded;
    }
    case CutsceneEvent::Kind::ShowVictory:
        m_IsVictoryShown = true;
        return true;
    }
    return false;
}

void CutsceneSystem::ApplyFinalPoses(const CutsceneDefinition& definition)
{
    for (const auto& pose : definition.FinalPoses)
    {
        std::shared_ptr<CharacterBase> actor;
        if (pose.EnemyId.empty())
        {
            actor = m_Objects->GetPlayer();
        }
        else
        {
            actor = m_Game->GetEnemies().Find(pose.EnemyId);
        }
        if (!actor || actor->IsDestroyRequested() || !actor->IsAlive())
        {
            const std::string name = pose.EnemyId.empty() ? "Player" : "#" + pose.EnemyId;
            ReportPlaybackError(definition.Id + " at end: Final pose target unavailable " + name);
            continue;
        }
        const auto& target = pose.Transform;
        const float yaw = DirectX::XMConvertToRadians(target.YawDegrees);
        const float difference = std::remainder(actor->GetWorldRotation().y - yaw, DirectX::XM_2PI);
        if (Vector3::DistanceSquared(actor->GetWorldPosition(), target.Position) < 1.0e-6f && std::abs(difference) < 1.0e-4f) continue;

        // 勝利ポーズを解除せず、座標だけを確定する。
        actor->GetMovement().StopAllMovement();
        Transform transform = actor->GetWorldTransform();
        transform.SetPosition(target.Position);
        transform.SetRotation(Vector3(0.0f, yaw, 0.0f));
        if (!actor->SetWorldTransform(transform))
        {
            const std::string name = pose.EnemyId.empty() ? "Player" : "#" + pose.EnemyId;
            ReportPlaybackError(definition.Id + " at end: Final pose failed for " + name);
        }
    }
}

// 通常演出を開始できない場合でも、通路と出現待ちの敵を進行不能にしない。
void CutsceneSystem::ApplyRequiredEvents(const CutsceneDefinition& definition)
{
    if (!m_Mechanisms || !m_Game || !m_Objects) return;
    using Kind = CutsceneEvent::Kind;
    for (const auto& event : definition.Events)
    {
        if (event.Type == Kind::OpenDoor || event.Type == Kind::CloseDoor)
        {
            if (FireEvent(event))
            {
                m_Mechanisms->FinishDoor(event.Name);
            }
        }
        else if (event.Type == Kind::SummonEnemies || event.Type == Kind::ChangeBgm)
        {
            if (!FireEvent(event))
            {
                OutputDebugStringA(("Required event failed: " + definition.Id + "\n").c_str());
            }
        }
    }
    ApplyFinalPoses(definition);
}

void CutsceneSystem::Finish()
{
    m_IsPlaying = false;
    if (m_Mechanisms)
    {
        for (const auto& event : m_Definition->Events)
        {
            if (event.Type == CutsceneEvent::Kind::OpenDoor || event.Type == CutsceneEvent::Kind::CloseDoor)
            {
                m_Mechanisms->FinishDoor(event.Name);
            }
        }
    }
    // 結果を残す演出でも、世界の速さとぼかしは残さない。
    m_WorldSpeed = 1.0f;
    m_BlurSeconds = 0.0f;
    s_BlurStrength = 0.0f;
    if (m_IsVictory) return;

    Restore();
    m_Definition.reset();
}

// カメラを通常の追従へ渡し、BGM の音量・戦闘の状態を演出前へ戻して、曲を止める。
void CutsceneSystem::Restore()
{
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->EndCutscene();
    }
    if (m_IsBgmDucked)
    {
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->SetBgmDucking(1.0f);
        }
        m_IsBgmDucked = false;
    }
    if (m_Game)
    {
        m_Game->GetEnemies().SetCombatEnabled(m_WasCombatEnabled);
    }
    m_Music.Stop();
    m_IsMusicClock = false;
    m_OverlayAlpha = 0.0f;
    m_WorldSpeed = 1.0f;
    m_BlurSeconds = 0.0f;
    s_BlurStrength = 0.0f;
}
