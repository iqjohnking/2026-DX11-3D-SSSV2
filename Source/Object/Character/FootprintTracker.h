#pragma once

#include <cstdint>
#include <unordered_map>

#include <SimpleMath.h>

#include "Graphics/Passes/FootprintSettings.h"

class CharacterBase;
class FootprintMap;
class ObjectManager;

// 足音や移動距離に合わせて、足跡の凹みを FootprintMap に押す。
// 歩きでは小さな凹みを押し、滑りでは大きな凹みを連ねて溝を作る。着地では大きめの凹みを一つ押す。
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

    static void UpdateCharacter(const CharacterBase& character, State& state, const FootprintStepSettings& step, FootprintMap& map);
    static void StampOnFootstep(State& state, const FootprintStepSettings& step, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& lead, bool isNewFootstep, FootprintMap& map);
    static void StampAlongPath(State& state, const FootprintStepSettings& step, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& delta, float distance, const DirectX::SimpleMath::Vector3& lead, bool isSliding, FootprintMap& map);

    FootprintSettings m_Settings;
    std::unordered_map<std::uint64_t, State> m_States;
};
