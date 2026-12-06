#include "Scene/Stage/Flow/StageCutscene.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "Camera/CameraManager.h"
#include "Object/Terrain/StageDoor.h"

using DirectX::SimpleMath::Vector3;

// ===== 準備 =====

StageCutscene::StageCutscene(StageCutsceneDefinition definition, std::function<std::shared_ptr<StageDoor>(const std::string&)> findDoor)
    : m_Definition(std::move(definition)), m_FindDoor(std::move(findDoor))
{
}

// ===== 開始 =====

bool StageCutscene::Begin()
{
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras || !cameras->BeginCutscene()) return false;

    const Camera& camera = cameras->GetCamera();
    m_GameplayPosition = camera.GetPosition();
    m_GameplayTarget = camera.GetTarget();
    m_FromPosition = m_GameplayPosition;
    m_FromTarget = m_GameplayTarget;
    m_StepIndex = 0;
    m_StepElapsed = 0.0f;
    return true;
}

// ===== 毎フレーム =====

// 時間を使わない手順（OpenDoor）は同じフレームで続けて実行する。手順の残り時間は次の手順へ持ち越さない。
bool StageCutscene::Update(float realDeltaTime)
{
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras) return true;

    m_StepElapsed += realDeltaTime;
    while (m_StepIndex < m_Definition.Steps.size())
    {
        const StageCutsceneStep& step = m_Definition.Steps[m_StepIndex];
        switch (step.Type)
        {
        case StageCutsceneStep::Kind::OpenDoor:
            if (const std::shared_ptr<StageDoor> door = m_FindDoor(step.DoorId))
            {
                door->Open();
            }
            Advance();
            continue;
        case StageCutsceneStep::Kind::WaitForDoor:
            if (const std::shared_ptr<StageDoor> door = m_FindDoor(step.DoorId); door && !door->IsOpen()) return false;
            Advance();
            continue;
        case StageCutsceneStep::Kind::Wait:
            if (m_StepElapsed < step.Seconds) return false;
            Advance();
            continue;
        case StageCutsceneStep::Kind::Camera:
        case StageCutsceneStep::Kind::CameraBack:
        {
            const bool isBack = step.Type == StageCutsceneStep::Kind::CameraBack;
            const Vector3& toPosition = isBack ? m_GameplayPosition : step.CameraPosition;
            const Vector3& toTarget = isBack ? m_GameplayTarget : step.CameraTarget;
            const float progress = std::clamp(m_StepElapsed / step.Seconds, 0.0f, 1.0f);
            const float blend = progress * progress * (3.0f - 2.0f * progress);
            const Vector3 position = Vector3::Lerp(m_FromPosition, toPosition, blend);
            const Vector3 target = Vector3::Lerp(m_FromTarget, toTarget, blend);
            Camera& camera = cameras->GetCamera();
            if (!camera.SetView(position, target))
            {
                camera.SetView(position, position + toTarget - toPosition);
            }
            if (progress < 1.0f) return false;
            Advance();
            continue;
        }
        }
    }
    return true;
}

// ===== 終了 =====

// 完了時も中断時も、演出前の遊び用カメラへ戻す。
void StageCutscene::End()
{
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->EndCutscene();
    }
}

// ===== 細部 =====

void StageCutscene::Advance()
{
    ++m_StepIndex;
    m_StepElapsed = 0.0f;
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        const Camera& camera = cameras->GetCamera();
        m_FromPosition = camera.GetPosition();
        m_FromTarget = camera.GetTarget();
    }
}

void StageCutscene::Skip()
{
    for (const StageCutsceneStep& step : m_Definition.Steps)
    {
        if (step.Type != StageCutsceneStep::Kind::OpenDoor) continue;

        if (const std::shared_ptr<StageDoor> door = m_FindDoor(step.DoorId))
        {
            door->FinishOpening();
        }
    }
}
