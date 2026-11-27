#include "Object/Character/FootprintTracker.h"

#include <cmath>

#include "Graphics/Passes/FootprintMap.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // これより遠くへ一度に移ったら瞬間移動として、間を足跡で埋めない。
    constexpr float kTeleportDistance = 5.0f;
    // 一フレームで押す凹みの上限（極端に速い移動で配列が膨らまないように）。
    constexpr int kMaxStampsPerFrame = 16;
}

void FootprintTracker::Update(const ObjectManager& objects, FootprintMap& map)
{
    if (!m_Settings.IsEnabled) return;

    std::unordered_map<std::uint64_t, State> nextStates;
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        const CharacterBase* character = dynamic_cast<const CharacterBase*>(object.get());
        if (!character || !character->IsAlive()) continue;

        const FootprintStepSettings& step = dynamic_cast<const PlayableCharacterBase*>(character) ? m_Settings.Player : m_Settings.Enemy;
        const std::unordered_map<std::uint64_t, State>::const_iterator found = m_States.find(character->GetId());
        State state = (found != m_States.end()) ? found->second : State{};
        const Vector3 position = character->GetTransform().GetPosition();
        const CharacterMovementComponent& movement = character->GetMovement();
        // 初めて見たフレームは数を覚えるだけにし、出現時に押さない。
        const std::uint32_t footsteps = character->GetFootstepCount();
        const bool isNewFootstep = state.HasFootstepCount && footsteps != state.FootstepCount;
        state.FootstepCount = footsteps;
        state.HasFootstepCount = true;
        if (!movement.IsGrounded())
        {
            state.WasGrounded = false;
            state.HasLastStamp = false;
            nextStates.emplace(character->GetId(), state);
            continue;
        }
        if (!state.WasGrounded && step.LandingScale > 0.0f)
        {
            map.AddStamp({Vector2(position.x, position.z), step.Radius * step.LandingScale, step.Strength});
            state.LastStamp = position;
            state.HasLastStamp = true;
        }
        state.WasGrounded = true;
        Vector3 delta = position - state.LastStamp;
        delta.y = 0.0f;
        float distance = delta.Length();
        if (!state.HasLastStamp || distance > kTeleportDistance)
        {
            // 出現・瞬間移動の直後は、ここを起点にするだけで押さない。
            state.LastStamp = position;
            state.HasLastStamp = true;
            nextStates.emplace(character->GetId(), state);
            continue;
        }
        Vector3 velocity = movement.GetVelocity();
        velocity.y = 0.0f;
        const float speed = velocity.Length();
        const bool isSliding = speed >= step.SlideSpeed;
        // 歩きは踏み出した足の位置へ寄せて、進む向きへ少し前に押す。
        const Vector3 lead = (speed > 0.05f && speed <= step.WalkSpeed) ? velocity / speed * step.WalkLead : Vector3::Zero;
        if (character->IsFootstepTimed() && !isSliding)
        {
            // 足音と同じ瞬間に、経路の中心へ小さな凹みを一つ押す。滑りに切り替わったらここから溝を続ける。
            if (isNewFootstep)
            {
                map.AddStamp({Vector2(position.x + lead.x, position.z + lead.z), step.Radius, step.Strength});
            }
            state.LastStamp = position;
            nextStates.emplace(character->GetId(), state);
            continue;
        }
        const float spacing = isSliding ? step.SlideSpacing : step.StepSpacing;
        // 間隔 0（足音で押す種類が足音を持たない時など）は距離では押さない。
        if (spacing <= 0.0f)
        {
            state.LastStamp = position;
            nextStates.emplace(character->GetId(), state);
            continue;
        }
        const float radius = isSliding ? step.SlideRadius : step.Radius;
        const Vector3 direction = (distance > 1.0e-4f) ? delta / distance : Vector3::Zero;
        for (int count = 0; distance >= spacing && count < kMaxStampsPerFrame; ++count)
        {
            state.LastStamp += direction * spacing;
            distance -= spacing;
            const Vector3 point = isSliding ? state.LastStamp : state.LastStamp + lead;
            map.AddStamp({Vector2(point.x, point.z), radius, step.Strength});
        }
        // 上限で打ち切った分は追わず、今の位置から数え直す。
        if (distance >= spacing)
        {
            state.LastStamp = position;
        }
        nextStates.emplace(character->GetId(), state);
    }
    m_States = std::move(nextStates);
}
