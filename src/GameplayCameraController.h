#pragma once

#include <cstdint>
#include "CameraControllerBase.h"

class GameObjectCollection;
class CollisionSystem;

// 場面が所有する第三者視点。追従対象は Id で毎回探し、削除後のポインターを保持しない。
class GameplayCameraController final : public CameraControllerBase
{
public:
    GameplayCameraController(const GameObjectCollection& objects, const CollisionSystem& collision,
        std::uint64_t targetId);
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;

private:
    const GameObjectCollection& m_Objects;
    const CollisionSystem& m_Collision;
    std::uint64_t m_TargetId;
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    bool m_ResetBehindTarget = true;
};
