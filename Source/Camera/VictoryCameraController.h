#pragma once

#include "Camera/CameraControllerBase.h"
#include "Scene/Stage/Flow/VictorySettings.h"

// 通常の追従を置き換え、開始時の視点から指定の構図へ一度だけ移動する。
class VictoryCameraController final : public CameraControllerBase
{
public:
    bool Initialize(const Camera& camera, const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings);
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;
    bool IsFinished() const { return m_ElapsedSeconds >= m_DurationSeconds; }
    // 次の Update で最後の構図にする。
    void Finish() { m_ElapsedSeconds = m_DurationSeconds; }

private:
    DirectX::SimpleMath::Vector3 m_StartPosition{};
    DirectX::SimpleMath::Vector3 m_StartTarget{};
    DirectX::SimpleMath::Vector3 m_EndPosition{};
    DirectX::SimpleMath::Vector3 m_EndTarget{};
    float m_DurationSeconds = 0.0f;
    float m_ElapsedSeconds = 0.0f;
};
