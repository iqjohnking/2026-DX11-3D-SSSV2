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

void FootprintTracker::Update(const ObjectManager& objects, FootprintMap* map)
{
    if (!m_Settings.IsEnabled)
    {
        map = nullptr;
    }

    std::unordered_map<std::uint64_t, State> nextStates;
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        CharacterBase* character = dynamic_cast<CharacterBase*>(object.get());
        if (!character || !character->IsAlive())
        {
            continue;
        }

        const bool isPlayable = dynamic_cast<const PlayableCharacterBase*>(character) != nullptr;
        if (!map && !isPlayable) continue;
        const FootprintStepSettings& step = isPlayable ? m_Settings.Player : m_Settings.Enemy;
        const std::unordered_map<std::uint64_t, State>::const_iterator found = m_States.find(character->GetId());
        State state = (found != m_States.end()) ? found->second : State{};
        UpdateCharacter(*character, state, step, map);
        nextStates.emplace(character->GetId(), state);
    }
    m_States = std::move(nextStates);
}

void FootprintTracker::UpdateCharacter(CharacterBase& character, State& state, const FootprintStepSettings& step, FootprintMap* map)
{
    const Vector3 position = character.GetTransform().GetPosition();
    const CharacterMovementComponent& movement = character.GetMovement();

    // 初めて見たフレームの足音回数は、次のフレームからの比較に使う。
    const std::uint32_t footsteps = character.GetFootstepCount();
    const bool isNewFootstep = state.HasFootstepCount && footsteps != state.FootstepCount;
    state.FootstepCount = footsteps;
    state.HasFootstepCount = true;

    if (!movement.IsGrounded())
    {
        state.WasGrounded = false;
        state.HasLastStamp = false;
        state.LastDashContact.reset();
        return;
    }

    if (!state.WasGrounded)
    {
        if (map && step.LandingScale > 0.0f)
        {
            map->AddStamp({Vector2(position.x, position.z), step.Radius * step.LandingScale, step.Strength});
            state.LastStamp = position;
            state.HasLastStamp = true;
        }
        character.OnFootprintContact(position, CharacterBase::FootprintContact::Landing);
    }
    state.WasGrounded = true;
    if (character.HasFootprintPushOffThisFrame())
    {
        if (map)
        {
            map->AddStamp({Vector2(position.x, position.z), step.Radius, step.Strength});
        }
        character.OnFootprintContact(position, CharacterBase::FootprintContact::PushOff);
        state.LastDashContact = position;
    }
    EmitDashContacts(character, state, position);

    Vector3 delta = position - state.LastStamp;
    delta.y = 0.0f;
    const float distance = delta.Length();
    if (!state.HasLastStamp || distance > kTeleportDistance)
    {
        // 出現・瞬間移動の直後は、ここを起点にするだけで押さない。
        state.LastStamp = position;
        state.HasLastStamp = true;
        return;
    }

    Vector3 velocity = movement.GetVelocity();
    velocity.y = 0.0f;
    const float speed = velocity.Length();
    const bool isSliding = map && (speed >= step.SlideSpeed || character.IsSlideFootprintAction());
    // 歩きは踏み出した足の位置へ寄せて、進む向きへ少し前に押す。
    const Vector3 lead = (speed > 0.05f && speed <= step.WalkSpeed) ? velocity / speed * step.WalkLead : Vector3::Zero;
    if (character.IsFootstepTimed() && !isSliding)
    {
        StampOnFootstep(character, state, step, position, lead, isNewFootstep, map);
    }
    else if (map)
    {
        StampAlongPath(state, step, position, delta, distance, lead, isSliding, *map);
    }
}

void FootprintTracker::EmitDashContacts(CharacterBase& character, State& state, const Vector3& position)
{
    const float spacing = character.GetDashFootContactSpacing();
    if (spacing <= 0.0f)
    {
        state.LastDashContact.reset();
        return;
    }
    if (!state.LastDashContact)
    {
        state.LastDashContact = position;
        return;
    }

    // 地面に沿う移動距離で数える。押し止められたときは、その場で発射を繰り返さない。
    Vector3& lastContact = *state.LastDashContact;
    const Vector3 delta = position - lastContact;
    float distance = std::hypot(delta.x, delta.z);
    if (distance < spacing) return;
    if (distance > kTeleportDistance)
    {
        lastContact = position;
        return;
    }

    const Vector3 step = delta * (spacing / distance);
    for (int count = 0; distance >= spacing && count < kMaxStampsPerFrame; ++count)
    {
        lastContact += step;
        distance -= spacing;
        character.OnFootprintContact(lastContact, CharacterBase::FootprintContact::PushOff);
    }
    if (distance >= spacing)
    {
        lastContact = position;
    }
}

void FootprintTracker::StampOnFootstep(CharacterBase& character, State& state, const FootprintStepSettings& step, const Vector3& position,
    const Vector3& lead, bool isNewFootstep, FootprintMap* map)
{
    if (isNewFootstep)
    {
        const Vector3 point = position + lead;
        if (map)
        {
            map->AddStamp({Vector2(point.x, point.z), step.Radius, step.Strength});
        }
        character.OnFootprintContact(point, CharacterBase::FootprintContact::Step);
    }

    // 滑りに切り替わったら、この位置から溝を続ける。
    state.LastStamp = position;
}

void FootprintTracker::StampAlongPath(State& state, const FootprintStepSettings& step, const Vector3& position,
    const Vector3& delta, float distance, const Vector3& lead, bool isSliding, FootprintMap& map)
{
    const float spacing = isSliding ? step.SlideSpacing : step.StepSpacing;
    // 間隔 0（足音で押す種類が足音を持たない時など）は距離では押さない。
    if (spacing <= 0.0f)
    {
        state.LastStamp = position;
        return;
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
}
