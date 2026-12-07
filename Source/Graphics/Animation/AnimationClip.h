#pragma once

#include <string>
#include <vector>

#include <SimpleMath.h>

struct VectorKey
{
    double Time = 0.0;
    DirectX::SimpleMath::Vector3 Value = DirectX::SimpleMath::Vector3::Zero;
};

struct QuaternionKey
{
    double Time = 0.0;
    DirectX::SimpleMath::Quaternion Value = DirectX::SimpleMath::Quaternion::Identity;
};

/// 一つのノードに対応する位置、回転、拡大率のキー列。
struct AnimationChannel
{
    int NodeIndex = -1;
    std::vector<VectorKey> Positions;
    std::vector<QuaternionKey> Rotations;
    std::vector<VectorKey> Scales;
};

struct AnimationTransform
{
    DirectX::SimpleMath::Vector3 Position = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Quaternion Rotation = DirectX::SimpleMath::Quaternion::Identity;
    DirectX::SimpleMath::Vector3 Scale = DirectX::SimpleMath::Vector3::One;
};

/// アニメーション再生中に発生するイベント。
struct AnimationEvent
{
    double Time = 0.0;
    std::string Name;
};

/// 骨格のノード番号に対応したアニメーション素材。キー時刻と Duration は Tick 単位。
class AnimationClip
{
public:
    std::string Name;
    double Duration = 0.0;
    double TicksPerSecond = 24.0;
    std::vector<AnimationChannel> Channels;
    std::vector<AnimationEvent> Events;

    static DirectX::SimpleMath::Vector3 SampleVector(
        const std::vector<VectorKey>& keys,
        double time,
        const DirectX::SimpleMath::Vector3& fallback);
    static DirectX::SimpleMath::Quaternion SampleQuaternion(
        const std::vector<QuaternionKey>& keys,
        double time,
        const DirectX::SimpleMath::Quaternion& fallback);
    static AnimationTransform DecomposeLocalMatrix(const DirectX::SimpleMath::Matrix& matrix);

    /// 指定ノードのキー列を借用して返す。存在しなければ nullptr。
    const AnimationChannel* FindChannel(int nodeIndex) const;
    AnimationTransform SampleTransform(
        int nodeIndex,
        double time,
        const DirectX::SimpleMath::Matrix& fallbackLocal) const;
    void SampleLocalMatrices(
        double time,
        const std::vector<DirectX::SimpleMath::Matrix>& fallbackLocals,
        std::vector<DirectX::SimpleMath::Matrix>& outLocals) const;
};
