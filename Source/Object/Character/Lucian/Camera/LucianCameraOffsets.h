#pragma once

#include <SimpleMath.h>

/// Lucian がゲーム中のカメラへ渡す支点のずらし。子機で上を向く時に支点を子機へ寄せる。
/// 値を作るだけで、カメラへの適用は GameplayCameraController が GetCameraPivotOffset で読んで行う。
class LucianCameraOffsets final
{
public:
    /// 支点の寄せ量を targetBlend へ followSpeed（1/秒）でゆっくり近づけ、followOffset（主役から子機の追従位置まで）に掛ける。
    /// deltaTime が 0 なら寄せ量は変えず、新しい followOffset で支点だけを計算し直す。
    void UpdateDronePivot(const DirectX::SimpleMath::Vector3& followOffset, float targetBlend, float followSpeed, float deltaTime);
    DirectX::SimpleMath::Vector3 GetPivotOffset() const { return m_PivotOffset; }

private:
    // 上を向くときにカメラの支点を子機へ寄せる量（0 から 1、ゆっくり追う）と、その結果のずらし。
    float m_DroneBlend = 0.0f;
    DirectX::SimpleMath::Vector3 m_PivotOffset = DirectX::SimpleMath::Vector3::Zero;
};
