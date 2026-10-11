#include "AnimationClip.h"

#include <DirectXMath.h>

using namespace DirectX::SimpleMath;

Vector3 AnimationClip::SampleVector(const std::vector<VectorKey>& keys, double time, const Vector3& fallback)
{
    if (keys.empty())
    {
        return fallback;
    }
    if (keys.size() == 1 || time <= keys.front().Time)
    {
        return keys.front().Value;
    }
    for (size_t i = 0; i + 1 < keys.size(); ++i)
    {
        if (time <= keys[i + 1].Time)
        {
            const double span = keys[i + 1].Time - keys[i].Time;
            const float t = span > 0.0 ? static_cast<float>((time - keys[i].Time) / span) : 0.0f;
            return keys[i].Value + (keys[i + 1].Value - keys[i].Value) * t;
        }
    }
    return keys.back().Value;
}

Quaternion AnimationClip::SampleQuaternion(const std::vector<QuaternionKey>& keys, double time,
                                           const Quaternion& fallback)
{
    if (keys.empty())
    {
        return fallback;
    }
    if (keys.size() == 1 || time <= keys.front().Time)
    {
        return keys.front().Value;
    }
    for (size_t i = 0; i + 1 < keys.size(); ++i)
    {
        if (time <= keys[i + 1].Time)
        {
            const double span = keys[i + 1].Time - keys[i].Time;
            const float t = span > 0.0 ? static_cast<float>((time - keys[i].Time) / span) : 0.0f;
            Quaternion result = Quaternion::Slerp(keys[i].Value, keys[i + 1].Value, t);
            result.Normalize();
            return result;
        }
    }
    return keys.back().Value;
}

AnimationTransform AnimationClip::DecomposeLocalMatrix(const Matrix& matrix)
{
    AnimationTransform transform{};
    DirectX::XMVECTOR scale{};
    DirectX::XMVECTOR rotation{};
    DirectX::XMVECTOR translation{};
    if (DirectX::XMMatrixDecompose(&scale, &rotation, &translation, matrix))
    {
        transform.Scale = Vector3(scale);
        transform.Rotation = Quaternion(rotation);
        transform.Position = Vector3(translation);
    }
    return transform;
}

const AnimationChannel* AnimationClip::FindChannel(int nodeIndex) const
{
    for (const AnimationChannel& channel : Channels)
    {
        if (channel.NodeIndex == nodeIndex)
        {
            return &channel;
        }
    }
    return nullptr;
}

AnimationTransform AnimationClip::SampleTransform(int nodeIndex, double time, const Matrix& fallbackLocal) const
{
    AnimationTransform fallback = DecomposeLocalMatrix(fallbackLocal);
    const AnimationChannel* channel = FindChannel(nodeIndex);
    if (channel == nullptr)
    {
        return fallback;
    }

    AnimationTransform transform{};
    transform.Position = SampleVector(channel->Positions, time, fallback.Position);
    transform.Rotation = SampleQuaternion(channel->Rotations, time, fallback.Rotation);
    transform.Scale = SampleVector(channel->Scales, time, fallback.Scale);
    return transform;
}

void AnimationClip::SampleLocalMatrices(double time, const std::vector<Matrix>& fallbackLocals,
                                        std::vector<Matrix>& outLocals) const
{
    outLocals = fallbackLocals;
    for (const AnimationChannel& channel : Channels)
    {
        if (channel.NodeIndex < 0 || static_cast<size_t>(channel.NodeIndex) >= outLocals.size())
        {
            continue;
        }

        const AnimationTransform transform =
            SampleTransform(channel.NodeIndex, time, fallbackLocals[channel.NodeIndex]);
        outLocals[channel.NodeIndex] = Matrix::CreateScale(transform.Scale) *
                                       Matrix::CreateFromQuaternion(transform.Rotation) *
                                       Matrix::CreateTranslation(transform.Position);
    }
}
