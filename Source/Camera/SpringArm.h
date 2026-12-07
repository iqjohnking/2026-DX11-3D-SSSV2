#pragma once

#include <SimpleMath.h>
#include <optional>

class ObjectBase;
class ObjectManager;

/// 追従対象からカメラまでの距離、補間、避障を設定する。
struct SpringArmSettings
{
    float ArmLength = 5.0f;
    /// 支点は追従対象からのワールド座標オフセット。
    DirectX::SimpleMath::Vector3 TargetOffset{0.0f, 1.0f, 0.0f};
    /// 臂端は yaw 基準のローカル座標。上下はワールド Y を維持する。
    DirectX::SimpleMath::Vector3 SocketOffset{0.0f, 1.0f, 0.0f};
    float PositionLagSpeed = 8.0f;
    /// 半径 0 は従来の位置追従。正の値では支点のずれを半径内に制限する。
    float DeadZoneRadius = 0.0f;
    float FocusCentering = 0.0f;
    bool IsCollisionEnabled = true;
    float CollisionMargin = 0.15f;
    float RecoverSpeed = 8.0f;
};

/// 追従位置から支点とアーム先端を計算する。障害物があるとアームを縮め、離れたときは元の長さに戻す。
class SpringArm final
{
public:
    const SpringArmSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const SpringArmSettings& settings);
    void ResetState();
    /// 自動旋回も同じ支点を参照するため、状態を変えずに次の位置を求める。
    DirectX::SimpleMath::Vector3 CalculatePivotPosition(const DirectX::SimpleMath::Vector3& targetPosition, float deltaTime, bool isSnap = false) const;
    /// ワールド座標上の支点からラジアン指定の角度でアームを伸ばし、補間と避障を適用する。
    void Update(
        const DirectX::SimpleMath::Vector3& targetPosition,
        float yaw,
        float pitch,
        const ObjectManager& objects,
        const ObjectBase* ignored,
        float deltaTime,
        bool isSnap = false,
        // 実行中だけの長さ。Area の保存値は変更しない。
        std::optional<float> armLength = std::nullopt,
        // false の間は設定に関わらず避障しない（2D は臂長を区域の固定値に保つ）。
        bool isCollisionAllowed = true,
        // true の間は旋回分を遅延させず円弧上で反映し、支点の移動と長さの変化だけを補間する。
        bool isRotationDirect = false);

    /// 位置追従または DeadZoneRadius を適用した支点。
    const DirectX::SimpleMath::Vector3& GetPivot() const { return m_Pivot; }
    /// 追従の遅れと避障を適用する前の先端位置。
    const DirectX::SimpleMath::Vector3& GetDesiredPosition() const { return m_DesiredPosition; }
    /// 補間と避障を適用した先端位置。
    const DirectX::SimpleMath::Vector3& GetEndPosition() const { return m_EndPosition; }
    const DirectX::SimpleMath::Vector3& GetForwardDirection() const { return m_Forward; }

private:
    SpringArmSettings m_Settings{};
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
