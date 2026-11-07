#pragma once

#include <SimpleMath.h>
#include <optional>

class CollisionSystem;
class ObjectBase;

struct CameraArmSettings
{
    float ArmLength = 5.0f;
    // 支点は追従対象からのワールド座標オフセット。
    DirectX::SimpleMath::Vector3 TargetOffset{0.0f, 1.0f, 0.0f};
    // 臂端は yaw 基準のローカル座標。上下はワールド Y を維持する。
    DirectX::SimpleMath::Vector3 SocketOffset{0.0f, 1.0f, 0.0f};
    float PositionLagSpeed = 8.0f;
    // 半径 0 は従来の位置追従。正の値では支点のずれを半径内に制限する。
    float FocusRadius = 0.0f;
    float FocusCentering = 0.0f;
    bool IsCollisionEnabled = true;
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
    // 自動旋回も同じ支点を参照するため、状態を変えずに次の位置を求める。
    DirectX::SimpleMath::Vector3 CalculatePivotPosition(const DirectX::SimpleMath::Vector3& targetPosition, float deltaTime, bool isSnap = false) const;
    void Update(
        const DirectX::SimpleMath::Vector3& targetPosition,
        float yaw,
        float pitch,
        const CollisionSystem& collision,
        const ObjectBase* ignored,
        float deltaTime,
        bool isSnap = false,
        // 実行中だけの長さ。Area の保存値は変更しない。
        std::optional<float> armLength = std::nullopt);

    // 位置追従または FocusRadius を適用した支点。
    const DirectX::SimpleMath::Vector3& GetPivot() const { return m_Pivot; }
    const DirectX::SimpleMath::Vector3& GetDesiredPosition() const { return m_DesiredPosition; }
    const DirectX::SimpleMath::Vector3& GetEndPosition() const { return m_EndPosition; }
    const DirectX::SimpleMath::Vector3& GetForwardDirection() const { return m_Forward; }
    float GetActualLength() const { return m_ActualLength; }
    bool IsColliding() const { return m_IsColliding; }

private:
    CameraArmSettings m_Settings{};
    DirectX::SimpleMath::Vector3 m_Pivot{};
    DirectX::SimpleMath::Vector3 m_DesiredPosition{};
    // 衝突補正済みの位置を追従補間の入力に戻さない。
    DirectX::SimpleMath::Vector3 m_LaggedPosition{};
    DirectX::SimpleMath::Vector3 m_EndPosition{};
    DirectX::SimpleMath::Vector3 m_Forward{0.0f, 0.0f, 1.0f};
    float m_ActualLength = 0.0f;
    bool m_IsInitialized = false;
    bool m_IsColliding = false;
    bool m_IsRecovering = false;
};
