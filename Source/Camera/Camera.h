#pragma once

#include <SimpleMath.h>
#include <optional>

// CameraManager が所有するカメラ。Assimp の左手系に合わせて行列を作る。
class Camera final
{
public:
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    float GetFieldOfView() const { return m_FieldOfView; }
    float GetNearPlane() const { return m_NearPlane; }
    float GetFarPlane() const { return m_FarPlane; }
    const DirectX::SimpleMath::Vector3& GetTarget() const { return m_Target; }
    // 位置と注視点が同じ場合、または視線が上方向と平行な場合は変更しない。
    bool SetView(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& target);
    // 視野角はラジアン。近距離は正、遠距離は近距離より大きくする。
    bool SetPerspective(float fieldOfView, float nearPlane, float farPlane);
    DirectX::SimpleMath::Matrix GetViewMatrix() const;
    DirectX::SimpleMath::Matrix GetProjectionMatrix(float aspectRatio) const;
    // 現在のカメラでワールド座標を左上原点の画面座標へ変換する。画面外・クリップ範囲外は返さない。
    std::optional<DirectX::SimpleMath::Vector2> ProjectToScreen(const DirectX::SimpleMath::Vector3& position, float width, float height) const;
private:
    DirectX::SimpleMath::Vector3 m_Position{3.0f, 2.0f, -4.0f};
    DirectX::SimpleMath::Vector3 m_Target{0.0f, 0.5f, 0.0f};
    float m_FieldOfView = DirectX::XM_PIDIV4;
    float m_NearPlane = 0.1f;
    float m_FarPlane = 1000.0f;
};
