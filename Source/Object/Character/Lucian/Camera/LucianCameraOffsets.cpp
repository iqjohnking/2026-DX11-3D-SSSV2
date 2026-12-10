#include "Object/Character/Lucian/Camera/LucianCameraOffsets.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

void LucianCameraOffsets::UpdateDronePivot(const Vector3& followOffset, float targetBlend, float followSpeed, float deltaTime)
{
    // 上を向く間は、主角の体に視界を塞がれないよう、カメラの支点を子機のほうへゆっくり寄せる。
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    m_DroneBlend += (targetBlend - m_DroneBlend) * (1.0f - std::exp(-followSpeed * safeDeltaTime));
    m_PivotOffset = followOffset * m_DroneBlend;
}
