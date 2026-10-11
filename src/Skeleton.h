#pragma once

#include <string>
#include <vector>

#include <SimpleMath.h>

struct SkeletonNode
{
    std::string Name;
    int ParentIndex = -1;
    DirectX::SimpleMath::Matrix Local = DirectX::SimpleMath::Matrix::Identity;
    DirectX::SimpleMath::Matrix Global = DirectX::SimpleMath::Matrix::Identity;
};

struct SkeletonBone
{
    std::string Name;
    int NodeIndex = -1;
    DirectX::SimpleMath::Matrix Offset = DirectX::SimpleMath::Matrix::Identity;
};

class Skeleton
{
public:
    std::vector<SkeletonNode> Nodes;
    std::vector<SkeletonBone> Bones;
    DirectX::SimpleMath::Matrix RootInverse = DirectX::SimpleMath::Matrix::Identity;

    int FindNodeIndex(const std::string& name) const;
    int FindBoneIndex(const std::string& name) const;
};
