#pragma once

#include <cstdint>
#include <unordered_map>

#include <SimpleMath.h>

#include "Graphics/Passes/FootprintSettings.h"

class FootprintMap;
class ObjectManager;

// 地面にいる角色の移動距離から、足跡の凹みを FootprintMap へ押す。
// 足の位置は追わず移動経路の中心に押す。歩きは一定間隔の小さな凹み、速い移動（衝刺・ノックバック）は大きな凹みを連ねた溝、
// 着地は大きめに一つ。
class FootprintTracker final
{
public:
    void SetSettings(const FootprintSettings& settings) { m_Settings = settings; }
    void Update(const ObjectManager& objects, FootprintMap& map);
    void Clear() { m_States.clear(); }

private:
    struct State
    {
        DirectX::SimpleMath::Vector3 LastStamp;
        bool HasLastStamp = false;
        std::uint32_t FootstepCount = 0;
        bool HasFootstepCount = false;
        bool WasGrounded = true;
    };
    FootprintSettings m_Settings;
    std::unordered_map<std::uint64_t, State> m_States;
};
