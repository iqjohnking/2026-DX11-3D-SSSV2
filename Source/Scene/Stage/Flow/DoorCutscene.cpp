#include "Scene/Stage/Flow/DoorCutscene.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Camera/CameraManager.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Object/ObjectBase.h"

using DirectX::SimpleMath::Vector3;

bool DoorCutscene::PreloadResources(const std::optional<DoorCutsceneSettings>& settings,
    const std::atomic_bool& cancelled, std::string& error)
{
    if (settings && !ParticleEffectPresets::Preload(settings->SmokeEffect, cancelled, error))
    {
        error = "Level.doorCutscene.smokeEffect: " + error;
        return false;
    }
    return true;
}

bool DoorCutscene::Initialize(const std::optional<DoorCutsceneSettings>& settings, std::string& error)
{
    m_Settings.reset();
    m_Door.reset();
    m_SmokeEmitters.clear();
    if (!settings) return true;

    ParticleEffectData data;
    if (!ParticleEffectPresets::Load(settings->SmokeEffect, data, error))
    {
        error = "Level.doorCutscene.smokeEffect: " + error;
        return false;
    }
    if (!data.IsLooping)
    {
        error = "Level.doorCutscene.smokeEffect must name a looping effect.";
        return false;
    }
    std::vector<std::unique_ptr<ParticleEmitter>> emitters;
    for (const Vector3& position : settings->SmokePositions)
    {
        std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
        if (!emitter->Initialize(data, error))
        {
            error = "Level.doorCutscene.smokeEffect: " + error;
            return false;
        }
        emitter->SetPosition(position);
        emitters.push_back(std::move(emitter));
    }
    m_Settings = settings;
    m_SmokeEmitters = std::move(emitters);
    return true;
}

void DoorCutscene::SetDoor(std::weak_ptr<ObjectBase> door)
{
    m_Door = std::move(door);
}

bool DoorCutscene::Begin()
{
    if (!m_Settings) return false;

    const std::shared_ptr<ObjectBase> door = m_Door.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!door || !door->IsActive() || !cameras || !cameras->BeginCutscene()) return false;

    m_ClosedDoorTransform = door->GetTransform();
    const Camera& camera = cameras->GetCamera();
    m_StartCameraPosition = camera.GetPosition();
    m_StartCameraTarget = camera.GetTarget();
    m_Elapsed = 0.0f;
    return true;
}

// 扉が失われた場合も完了として扱い、後片付けは End に任せる。
bool DoorCutscene::Update(float realDeltaTime)
{
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    const std::shared_ptr<ObjectBase> door = m_Door.lock();
    if (!m_Settings || !cameras || !door || !door->IsActive() || door->IsDestroyRequested()) return true;

    const float previousTime = m_Elapsed;
    const float openStart = m_Settings->CameraBlendSeconds;
    const float openEnd = openStart + m_Settings->OpenSeconds;
    const float returnStart = openEnd + m_Settings->HoldSeconds;
    const float end = returnStart + m_Settings->CameraBlendSeconds;
    const float elapsed = std::min(previousTime + realDeltaTime, end);
    m_Elapsed = elapsed;

    // 煙の発射元は床の継ぎ目に固定し、扉が沈んでも一緒に下げない。
    if (previousTime < openStart && elapsed >= openStart)
    {
        for (const std::unique_ptr<ParticleEmitter>& emitter : m_SmokeEmitters)
        {
            const Vector3 position = emitter->GetPosition();
            emitter->Play(position);
        }
    }
    if (elapsed >= openStart && previousTime < openEnd)
    {
        const float openTime = elapsed - openStart;
        const bool isDoorOpen = elapsed >= openEnd;
        const float progress = isDoorOpen ? 1.0f : openTime / m_Settings->OpenSeconds;
        const float travel = progress * progress * (3.0f - 2.0f * progress);
        const float phase = DirectX::XM_2PI * m_Settings->ShakeFrequency * openTime;
        const float shake = std::sin(phase) * m_Settings->ShakeDistance * (1.0f - progress);
        Transform transform = m_ClosedDoorTransform;
        Vector3 position = transform.GetPosition();
        position.y -= m_Settings->DropDistance * travel;
        position.z += shake;
        transform.SetPosition(position);
        door->SetTransform(transform);
        if (isDoorOpen)
        {
            for (const std::unique_ptr<ParticleEmitter>& emitter : m_SmokeEmitters)
            {
                emitter->Stop();
            }
        }
    }

    const float blendIn = std::clamp(elapsed / m_Settings->CameraBlendSeconds, 0.0f, 1.0f);
    const float blendOut = std::clamp((elapsed - returnStart) / m_Settings->CameraBlendSeconds, 0.0f, 1.0f);
    const float shotWeight = blendIn - blendOut;
    const float blend = shotWeight * shotWeight * (3.0f - 2.0f * shotWeight);
    const Vector3 cameraPosition = Vector3::Lerp(m_StartCameraPosition, m_Settings->CameraPosition, blend);
    const Vector3 cameraTarget = Vector3::Lerp(m_StartCameraTarget, m_Settings->CameraTarget, blend);
    Camera& camera = cameras->GetCamera();
    if (!camera.SetView(cameraPosition, cameraTarget))
    {
        camera.SetView(cameraPosition, cameraPosition + m_Settings->CameraTarget - m_Settings->CameraPosition);
    }
    return elapsed >= end;
}

bool DoorCutscene::CanSkip() const
{
    return m_Settings && m_Settings->IsSkippable;
}

// 扉を沈み切った位置へ置き、暗転中に出た煙も消す。煙の停止とカメラの復帰は End が行う。
void DoorCutscene::Skip()
{
    for (const std::unique_ptr<ParticleEmitter>& emitter : m_SmokeEmitters)
    {
        emitter->ClearParticles();
    }
    const std::shared_ptr<ObjectBase> door = m_Door.lock();
    if (!m_Settings || !door || !door->IsActive() || door->IsDestroyRequested()) return;

    Transform transform = m_ClosedDoorTransform;
    Vector3 position = transform.GetPosition();
    position.y -= m_Settings->DropDistance;
    transform.SetPosition(position);
    door->SetTransform(transform);
}

// 完了時も中断時も、煙を止めて遊び用カメラへ戻す。扉は沈んだ位置のまま残す。
void DoorCutscene::End()
{
    for (const std::unique_ptr<ParticleEmitter>& emitter : m_SmokeEmitters)
    {
        emitter->Stop();
    }
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->EndCutscene();
    }
    m_Door.reset();
}
