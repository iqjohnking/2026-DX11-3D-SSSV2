#pragma once

#include <string>
#include <vector>

#include <SimpleMath.h>

/// 親の番号と、読み込み時のローカル姿勢・合成済み姿勢。
struct SkeletonNode
{
    std::string Name;
    int ParentIndex = -1;
    DirectX::SimpleMath::Matrix Local = DirectX::SimpleMath::Matrix::Identity;
    DirectX::SimpleMath::Matrix Global = DirectX::SimpleMath::Matrix::Identity;
};

/// スキニングに使うノード番号と、インポートした逆バインド行列。
struct SkeletonBone
{
    std::string Name;
    int NodeIndex = -1;
    DirectX::SimpleMath::Matrix Offset = DirectX::SimpleMath::Matrix::Identity;
};

/// モデルのノード階層と、頂点のスキニングに使う骨の対応を保持する。
class Skeleton
{
public:
    std::vector<SkeletonNode> Nodes;
    std::vector<SkeletonBone> Bones;
    DirectX::SimpleMath::Matrix RootInverse = DirectX::SimpleMath::Matrix::Identity;

    int FindNodeIndex(const std::string& name) const;
    int FindBoneIndex(const std::string& name) const;
};
