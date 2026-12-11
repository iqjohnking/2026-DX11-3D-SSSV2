#pragma once

#include <SimpleMath.h>
#include <optional>

/// CameraManager が所有するカメラ。Assimp の左手系に合わせて行列を作る。
class Camera final
{
public:
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    float GetFieldOfView() const { return m_FieldOfView; }
    float GetNearPlane() const { return m_NearPlane; }
    float GetFarPlane() const { return m_FarPlane; }
    const DirectX::SimpleMath::Vector3& GetTarget() const { return m_Target; }
    /// 視線が有限で、十分な長さがあり、上下方向とほぼ平行でなければ視点を更新する。条件を満たさなければ false。
    bool SetView(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& target);
    /// 視野角は 0 より大きく π 未満のラジアン。近距離は正、遠距離は近距離より大きくする。有限でない値も拒否する。
    bool SetPerspective(float fieldOfView, float nearPlane, float farPlane);
    /// 視線を軸にした傾き（ラジアン）。正でカメラが左へ傾く。
    void SetRoll(float roll) { m_Roll = roll; }
    DirectX::SimpleMath::Matrix GetViewMatrix() const;
    /// 左手系の透視投影行列。aspectRatio は画面の幅を高さで割った値。
    DirectX::SimpleMath::Matrix GetProjectionMatrix(float aspectRatio) const;
    /// ワールド座標を左上原点の画面座標に変換する。画面サイズが無効、または点が視錐台の外なら std::nullopt。
    std::optional<DirectX::SimpleMath::Vector2> ProjectToScreen(const DirectX::SimpleMath::Vector3& position, float width, float height) const;
private:
    DirectX::SimpleMath::Vector3 m_Position{3.0f, 2.0f, -4.0f};
    DirectX::SimpleMath::Vector3 m_Target{0.0f, 0.5f, 0.0f};
    float m_FieldOfView = DirectX::XM_PIDIV4;
    float m_Roll = 0.0f;
    float m_NearPlane = 0.1f;
    float m_FarPlane = 1000.0f;
};
