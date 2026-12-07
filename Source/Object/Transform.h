#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <SimpleMath.h>

/// 拡縮・回転・移動を表す値。親子関係は TransformNode が持つ。
class Transform final
{
public:
    const DirectX::SimpleMath::Vector3& GetPosition() const { return m_Position; }
    const DirectX::SimpleMath::Vector3& GetRotation() const { return m_Rotation; }
    const DirectX::SimpleMath::Vector3& GetScale() const { return m_Scale; }
    void SetPosition(const DirectX::SimpleMath::Vector3& value) { m_Position = value; }
    /// 回転はラジアン。X: pitch、Y: yaw、Z: roll。
    void SetRotation(const DirectX::SimpleMath::Vector3& value) { m_Rotation = value; }
    void SetScale(const DirectX::SimpleMath::Vector3& value) { m_Scale = value; }
    DirectX::SimpleMath::Matrix GetRotationMatrix() const
    {
        return DirectX::SimpleMath::Matrix::CreateFromYawPitchRoll(m_Rotation.y, m_Rotation.x, m_Rotation.z);
    }

    DirectX::SimpleMath::Matrix GetMatrix() const
    {
        using DirectX::SimpleMath::Matrix;
        return Matrix::CreateScale(m_Scale) * GetRotationMatrix() * Matrix::CreateTranslation(m_Position);
    }

    static DirectX::SimpleMath::Matrix ComposeMatrix(const DirectX::SimpleMath::Matrix& local,
        const DirectX::SimpleMath::Matrix& parentWorld)
    {
        return local * parentWorld;
    }

    /// 正の一様拡縮を持つ親の下で、ローカル姿勢をワールド姿勢へ合成する。
    static Transform Compose(const Transform& local, const Transform& parent)
    {
        using DirectX::SimpleMath::Vector3;
        Transform result;
        result.SetPosition(Vector3::Transform(local.GetPosition(), parent.GetMatrix()));
        result.SetRotation(ComposeMatrix(local.GetRotationMatrix(), parent.GetRotationMatrix()).ToEuler());
        result.SetScale(local.GetScale() * parent.GetScale().x);
        return result;
    }

    static DirectX::SimpleMath::Vector3 ToLocalPosition(const DirectX::SimpleMath::Vector3& worldPosition, const Transform& parent)
    {
        using DirectX::SimpleMath::Vector3;
        const Vector3 offset = worldPosition - parent.GetPosition();
        return Vector3::TransformNormal(offset, parent.GetRotationMatrix().Transpose()) / parent.GetScale().x;
    }

    static Transform RelativeTo(const Transform& world, const Transform& parent)
    {
        Transform result;
        result.SetPosition(ToLocalPosition(world.GetPosition(), parent));
        result.SetRotation(ComposeMatrix(world.GetRotationMatrix(), parent.GetRotationMatrix().Transpose()).ToEuler());
        result.SetScale(world.GetScale() / parent.GetScale().x);
        return result;
    }

    float GetLargestScale() const
    {
        return std::max({std::abs(m_Scale.x), std::abs(m_Scale.y), std::abs(m_Scale.z)});
    }

    static bool CanParent(const DirectX::SimpleMath::Vector3& scale)
    {
        return std::isfinite(scale.x) && scale.x > 0.0f && scale.x == scale.y && scale.x == scale.z;
    }

    static bool IsUpright(const DirectX::SimpleMath::Matrix& world)
    {
        constexpr float kTolerance = 1.0e-5f;
        const DirectX::SimpleMath::Vector3 up = world.Up();
        const float length = up.Length();
        if (!std::isfinite(length) || !(length > 0.0f)) return false;
        return up.y > 0.0f && std::abs(up.x) <= length * kTolerance && std::abs(up.z) <= length * kTolerance;
    }

    bool operator==(const Transform&) const = default;

private:
    DirectX::SimpleMath::Vector3 m_Position{0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Vector3 m_Rotation{0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Vector3 m_Scale{1.0f, 1.0f, 1.0f};
};


/// シーンの物体、骨の取付点、ワールドに残す描画要素で同じ座標の計算を使う。
class TransformNode final
{
public:
    Transform GetLocalTransform() const
    {
        return m_LocalMatrix ? GetSrt(*m_LocalMatrix) : m_Local;
    }

    DirectX::SimpleMath::Vector3 GetLocalPosition() const
    {
        return m_LocalMatrix ? m_LocalMatrix->Translation() : m_Local.GetPosition();
    }

    bool CanParentSrt() const
    {
        const std::shared_ptr<const TransformNode> parent = GetParent();
        return CanParentLocalSrt() && (!parent || parent->CanParentSrt());
    }

    bool CanParentLocalSrt() const
    {
        if (!m_LocalMatrix) return Transform::CanParent(m_Local.GetScale());
        DirectX::SimpleMath::Matrix local = *m_LocalMatrix;
        DirectX::SimpleMath::Vector3 scale;
        DirectX::SimpleMath::Quaternion rotation;
        DirectX::SimpleMath::Vector3 position;
        return local.Decompose(scale, rotation, position) && Transform::CanParent(scale);
    }
    void SetLocalTransform(const Transform& local)
    {
        m_Local = local;
        m_LocalMatrix.reset();
    }

    /// ローカル行列をそのまま保存する。ワールド行列を求めるときに親の行列と合成する。
    void SetLocalMatrix(const DirectX::SimpleMath::Matrix& local) { m_LocalMatrix = local; }
    DirectX::SimpleMath::Matrix GetLocalMatrix() const
    {
        return m_LocalMatrix ? *m_LocalMatrix : m_Local.GetMatrix();
    }

    std::shared_ptr<const TransformNode> GetParent() const { return m_Parent.lock(); }

    bool SetParent(const std::shared_ptr<const TransformNode>& parent)
    {
        for (std::shared_ptr<const TransformNode> ancestor = parent; ancestor; ancestor = ancestor->GetParent())
        {
            if (ancestor.get() == this) return false;
        }
        m_Parent = parent;
        return true;
    }

    bool SetParentKeepingWorld(const std::shared_ptr<const TransformNode>& parent)
    {
        const std::shared_ptr<const TransformNode> previous = GetParent();
        if (previous == parent) return true;
        if (m_LocalMatrix || (previous && !previous->CanParentSrt()) || (parent && !parent->CanParentSrt()))
        {
            const DirectX::SimpleMath::Matrix world = GetWorldMatrix();
            if (!SetParent(parent)) return false;
            SetWorldMatrix(world);
            return true;
        }
        const Transform world = GetWorldTransform();
        if (!SetParent(parent)) return false;
        SetLocalTransform(parent ? Transform::RelativeTo(world, parent->GetWorldTransform()) : world);
        return true;
    }

    DirectX::SimpleMath::Matrix GetWorldMatrix() const
    {
        if (const std::shared_ptr<const TransformNode> parent = GetParent())
        {
            return Transform::ComposeMatrix(GetLocalMatrix(), parent->GetWorldMatrix());
        }
        return GetLocalMatrix();
    }

    Transform GetWorldTransform() const
    {
        if (!m_LocalMatrix)
        {
            if (const std::shared_ptr<const TransformNode> parent = GetParent())
            {
                if (parent->CanParentSrt())
                {
                    return Transform::Compose(m_Local, parent->GetWorldTransform());
                }
            }
            else
            {
                return m_Local;
            }
        }
        return GetSrt(GetWorldMatrix());
    }

    DirectX::SimpleMath::Vector3 GetWorldPosition() const
    {
        const DirectX::SimpleMath::Vector3 position = GetLocalPosition();
        if (const std::shared_ptr<const TransformNode> parent = GetParent())
        {
            return DirectX::SimpleMath::Vector3::Transform(position, parent->GetWorldMatrix());
        }
        return position;
    }

    void SetLocalPosition(const DirectX::SimpleMath::Vector3& position)
    {
        if (m_LocalMatrix)
        {
            m_LocalMatrix->Translation(position);
            return;
        }
        m_Local.SetPosition(position);
    }

    DirectX::SimpleMath::Vector3 ToLocalPosition(const DirectX::SimpleMath::Vector3& worldPosition) const
    {
        if (const std::shared_ptr<const TransformNode> parent = GetParent())
        {
            return DirectX::SimpleMath::Vector3::Transform(worldPosition, parent->GetWorldMatrix().Invert());
        }
        return worldPosition;
    }

    void SetWorldPosition(const DirectX::SimpleMath::Vector3& position)
    {
        SetLocalPosition(ToLocalPosition(position));
    }

    void SetWorldMatrix(const DirectX::SimpleMath::Matrix& world)
    {
        if (const std::shared_ptr<const TransformNode> parent = GetParent())
        {
            SetLocalMatrix(Transform::ComposeMatrix(world, parent->GetWorldMatrix().Invert()));
            return;
        }
        SetLocalMatrix(world);
    }

private:
    static Transform GetSrt(DirectX::SimpleMath::Matrix matrix)
    {
        using namespace DirectX::SimpleMath;
        Vector3 scale;
        Quaternion rotation;
        Vector3 position;
        Transform result;
        result.SetPosition(matrix.Translation());
        if (matrix.Decompose(scale, rotation, position))
        {
            result.SetScale(scale);
            result.SetRotation(rotation.ToEuler());
        }
        return result;
    }

    Transform m_Local;
    std::optional<DirectX::SimpleMath::Matrix> m_LocalMatrix;
    std::weak_ptr<const TransformNode> m_Parent;
};
