#pragma once

#include <SimpleMath.h>

class CollisionSystem;

struct CameraArmSettings
{
    float ArmLength = 5.0f;
    // 支点は追従対象からのワールド座標オフセット。
    DirectX::SimpleMath::Vector3 TargetOffset{0.0f, 1.0f, 0.0f};
    // 臂端は yaw 基準のローカル座標。上下はワールド Y を維持する。
    DirectX::SimpleMath::Vector3 SocketOffset{0.0f, 1.0f, 0.0f};
    float PositionLagSpeed = 8.0f;
    bool CollisionEnabled = true;
    float CollisionMargin = 0.15f;
    float RecoverSpeed = 8.0f;
};

// Camera や追従対象を所有せず、臂端の位置だけを計算する。
class CameraArm final
{
public:
    const CameraArmSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const CameraArmSettings& settings);
    void ResetState();
    void Update(
        const DirectX::SimpleMath::Vector3& targetPosition,
        float yaw,
        float pitch,
        const CollisionSystem& collision,
        float deltaTime,
        bool snap = false);

    // 追従補間済みの支点。注視点もこの支点を基準にする。
    const DirectX::SimpleMath::Vector3& GetPivot() const { return m_Pivot; }
    const DirectX::SimpleMath::Vector3& GetDesiredPosition() const { return m_DesiredPosition; }
    const DirectX::SimpleMath::Vector3& GetEndPosition() const { return m_EndPosition; }
    const DirectX::SimpleMath::Vector3& GetForwardDirection() const { return m_Forward; }
    float GetActualLength() const { return m_ActualLength; }
    bool HasCollision() const { return m_HasCollision; }

private:
    CameraArmSettings m_Settings{};
    DirectX::SimpleMath::Vector3 m_Pivot{};
    DirectX::SimpleMath::Vector3 m_DesiredPosition{};
    // 衝突補正済みの位置を追従補間の入力に戻さない。
    DirectX::SimpleMath::Vector3 m_LaggedPosition{};
    DirectX::SimpleMath::Vector3 m_EndPosition{};
    DirectX::SimpleMath::Vector3 m_Forward{0.0f, 0.0f, 1.0f};
    float m_ActualLength = 0.0f;
    bool m_Initialized = false;
    bool m_HasCollision = false;
    bool m_Recovering = false;
};
