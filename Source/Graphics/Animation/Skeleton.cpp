#include "Graphics/Animation/Skeleton.h"

int Skeleton::FindNodeIndex(const std::string& name) const
{
    for (size_t i = 0; i < Nodes.size(); ++i)
    {
        if (Nodes[i].Name == name)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int Skeleton::FindBoneIndex(const std::string& name) const
{
    for (size_t i = 0; i < Bones.size(); ++i)
    {
        if (Bones[i].Name == name)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}
