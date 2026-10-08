#pragma once

#include <SimpleMath.h>

// 位置・回転・拡大率から、行ベクトル用のワールド行列を作る。
class Transform final
{
public:
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    const DirectX::SimpleMath::Vector3& GetRotation() const { return m_Rotation; }
    const DirectX::SimpleMath::Vector3& GetScale() const { return m_Scale; }
    void SetPosition(const DirectX::SimpleMath::Vector3& value) { m_Position = value; }
    // 回転はラジアン。X: pitch、Y: yaw、Z: roll。
    void SetRotation(const DirectX::SimpleMath::Vector3& value) { m_Rotation = value; }
    void SetScale(const DirectX::SimpleMath::Vector3& value) { m_Scale = value; }
    DirectX::SimpleMath::Matrix GetWorldMatrix() const
    {
        using DirectX::SimpleMath::Matrix;
        return Matrix::CreateScale(m_Scale) *
               Matrix::CreateFromYawPitchRoll(m_Rotation.y, m_Rotation.x, m_Rotation.z) *
               Matrix::CreateTranslation(m_Position);
    }
private:
    DirectX::SimpleMath::Vector3 m_Position{0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Vector3 m_Rotation{0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Vector3 m_Scale{1.0f, 1.0f, 1.0f};
};
