#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "Audio/SoundDefinitionsLoader.h"
#include "Camera/CameraShotSettingsLoader.h"
#include "Collision/AttackSettingsLoader.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/CharacterEvent.h"

#include "File/JsonData.h"
#if defined(_DEBUG)
#include "File/AssetPath.h"
#include "File/JsonFile.h"
#endif

#include "Object/Character/CharacterMovementSettingsLoader.h"
#include "Object/Character/CounterWarningSettingsLoader.h"

// ===== 読み込み =====

namespace
{
    using Json = nlohmann::json;
    constexpr int kFormatVersion = 1;

    using ActionMember = EnemyRobotActionSettings EnemyRobotActionSettingsSet::*;
    constexpr std::array<std::pair<const char*, ActionMember>, 7> kActions =
    {{
        {"Idle", &EnemyRobotActionSettingsSet::Idle},
        {"Walk", &EnemyRobotActionSettingsSet::Walk},
        {"WalkBack", &EnemyRobotActionSettingsSet::WalkBack},
        {"Run", &EnemyRobotActionSettingsSet::Run},
        {"Shoot", &EnemyRobotActionSettingsSet::Shoot},
        {"Damaged", &EnemyRobotActionSettingsSet::Damaged},
        {"Dead", &EnemyRobotActionSettingsSet::Dead},
    }};

    using AnimationMember = EnemyRobotAnimationDefinition EnemyRobotAnimationDefinitionSet::*;
    constexpr std::array<std::pair<const char*, AnimationMember>, 10> kAnimations =
    {{
        {"Idle", &EnemyRobotAnimationDefinitionSet::Idle},
        {"Walk", &EnemyRobotAnimationDefinitionSet::Walk},
        {"WalkBack", &EnemyRobotAnimationDefinitionSet::WalkBack},
        {"Run", &EnemyRobotAnimationDefinitionSet::Run},
        {"Shoot", &EnemyRobotAnimationDefinitionSet::Shoot},
        {"ElectricDischarge", &EnemyRobotAnimationDefinitionSet::ElectricDischarge},
        {"JumpKick", &EnemyRobotAnimationDefinitionSet::JumpKick},
        {"JumpKickLand", &EnemyRobotAnimationDefinitionSet::JumpKickLand},
        {"Damage", &EnemyRobotAnimationDefinitionSet::Damage},
        {"Death", &EnemyRobotAnimationDefinitionSet::Death},
    }};

    void ReadAction(const Json& object, EnemyRobotActionSettings& action, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"detectionRange", "stopDistance", "maxSpeed", "turnSpeed"}, isAllRequired, context);
        JsonData::ReadNonNegative(object, "detectionRange", action.DetectionRange, context);
        JsonData::ReadNonNegative(object, "stopDistance", action.StopDistance, context);
        JsonData::ReadNonNegative(object, "maxSpeed", action.MaxSpeed, context);
        JsonData::ReadNonNegative(object, "turnSpeed", action.TurnSpeed, context);
    }

    void ReadEvents(
        const Json& object,
        const char* key,
        std::vector<AnimationEventMarker>& events,
        const std::string& context)
    {
        if (!object.contains(key)) return;

        const Json& entries = object.at(key);
        const std::string path = context + "." + key;
        if (!entries.is_array())
        {
            JsonData::Fail(path, "expected an array.");
        }
        std::vector<AnimationEventMarker> result;
        for (std::size_t index = 0; index < entries.size(); ++index)
        {
            const std::string entryPath = path + "[" + std::to_string(index) + "]";
            const Json& entry = entries[index];
            JsonData::CheckKeys(entry, {"atClipRatio", "name", "repeat", "playback"}, false, entryPath);
            for (const char* required : {"atClipRatio", "name", "repeat"})
            {
                if (!entry.contains(required)) JsonData::Fail(entryPath + "." + required, "is required.");
            }
            AnimationEventMarker marker;
            JsonData::Read(entry, "atClipRatio", marker.ClipRatio, entryPath);
            JsonData::Read(entry, "name", marker.Name, entryPath);
            JsonData::ReadEnum(entry, "repeat", marker.Repeat, {{"once", AnimationEventRepeat::Once}, {"eachLoop", AnimationEventRepeat::EachLoop}}, entryPath);
            if (entry.contains("playback"))
            {
                if (CharacterEvent::GetKind(marker.Name) != CharacterEvent::Kind::Sound)
                {
                    JsonData::Fail(entryPath + ".playback", "is only valid for Sound events.");
                }
                JsonData::ReadEnum(entry, "playback", marker.Playback, {{"OneShot", SoundPlayback::OneShot},
                    {"UntilAnimationEnd", SoundPlayback::UntilAnimationEnd}}, entryPath);
            }
            if (marker.ClipRatio < 0.0 || marker.ClipRatio > 1.0 || marker.Name.empty())
            {
                JsonData::Fail(entryPath, "time must be 0 to 1 and the name must not be empty.");
            }
            result.push_back(std::move(marker));
        }
        events = std::move(result);
    }

    void ReadAnimation(
        const Json& object,
        EnemyRobotAnimationDefinition& animation,
        bool isAllRequired,
        const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "loop", "playbackSpeed", "blendSeconds", "events"}, isAllRequired,
            context);
        JsonData::Read(object, "animationFile", animation.AnimationFile, context);
        JsonData::Read(object, "loop", animation.IsLooping, context);
        JsonData::Read(object, "playbackSpeed", animation.PlaybackSpeed, context);
        JsonData::Read(object, "blendSeconds", animation.BlendSeconds, context);
        ReadEvents(object, "events", animation.Events, context);
        for (std::size_t index = 0; index < animation.Events.size(); ++index)
        {
            const AnimationEventMarker& event = animation.Events[index];
            const std::string eventContext = context + ".events[" + std::to_string(index) + "]";
            if (!animation.IsLooping && event.Repeat == AnimationEventRepeat::EachLoop)
            {
                JsonData::Fail(eventContext + ".repeat", "eachLoop requires a looping animation.");
            }
            const bool isValidName = ((context.ends_with(".Walk") || context.ends_with(".WalkBack")) && event.Name == "Footstep") ||
                (context.ends_with(".Shoot") && (event.Name == "Shoot" || event.Name == "ShootEnd")) ||
                (context.ends_with(".ElectricDischarge") && event.Name == "Discharge") ||
                (context.ends_with(".JumpKick") && (event.Name == "Takeoff" || event.Name == "KickStart" || event.Name == "KickEnd")) ||
                (context.ends_with(".Damage") && event.Name == "DamageEnd") || (context.ends_with(".Death") && event.Name == "DeathRemove");
            if (!isValidName && CharacterEvent::GetKind(event.Name) == CharacterEvent::Kind::Invalid)
            {
                JsonData::Fail(eventContext + ".name", "unknown event for this action.");
            }
        }
    }

    // 最上位の鍵の確認は呼び出し側が行う。
    EnemyRobotData ReadCharacter(const Json& document, const std::string& context)
    {
        EnemyRobotData data;
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0)
        {
            JsonData::Fail(context + ".maxHealth", "must be positive.");
        }
        JsonData::ReadNonNegative(document, "chaseSeconds", data.ChaseSeconds, context);
        JsonData::ReadPositive(document, "returnStuckSeconds", data.ReturnStuckSeconds, context);
        JsonData::ReadNonNegative(document, "returnArrivalDistance", data.ReturnArrivalDistance, context);
        JsonData::ReadPositive(document, "returnProgressDistance", data.ReturnProgressDistance, context);
        JsonData::Read(document, "deathEffect", data.DeathEffect, context);
        if (data.DeathEffect.empty()) JsonData::Fail(context + ".deathEffect", "must not be empty.");

        CharacterMovementSettingsLoader::Read(JsonData::Object(document, "movement", context), data.Movement, context + ".movement");

        const std::string bodyContext = context + ".body";
        const Json& body = JsonData::Object(document, "body", context);
        JsonData::CheckKeys(body, {"radius", "height", "hitFlashSeconds", "hitFlashColor"}, true, bodyContext);
        JsonData::Read(body, "radius", data.Body.Radius, bodyContext);
        JsonData::Read(body, "height", data.Body.Height, bodyContext);
        JsonData::Read(body, "hitFlashSeconds", data.Body.HitFlashSeconds, bodyContext);
        JsonData::Read(body, "hitFlashColor", data.Body.HitFlashColor, bodyContext);
        if (data.Body.Radius <= 0.0f || data.Body.Height <= 0.0f || data.Body.HitFlashSeconds < 0.0f)
        {
            JsonData::Fail(bodyContext, "radius and height must be positive and the flash time must not be negative.");
        }
        const DirectX::SimpleMath::Vector3& flashColor = data.Body.HitFlashColor;
        if (flashColor.x < 0.0f || flashColor.y < 0.0f || flashColor.z < 0.0f)
        {
            JsonData::Fail(bodyContext + ".hitFlashColor", "must not be negative.");
        }

        EnemyRobotActionSettings defaults;
        ReadAction(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
        const Json& actions = JsonData::Object(document, "actions", context);
        const std::string actionsContext = context + ".actions";
        JsonData::CheckKeys(actions, {"Idle", "Walk", "WalkBack", "Run", "Shoot", "Damaged", "Dead"}, true,
            actionsContext);
        for (const auto& [name, member] : kActions)
        {
            EnemyRobotActionSettings& action = data.Actions.*member;
            action = defaults;
            ReadAction(JsonData::Object(actions, name, actionsContext), action, false, actionsContext + "." + name);
        }
        return data;
    }

    EnemyRobotElectricAttackSettings ReadElectricAttack(const Json& object, const std::string& context)
    {
        JsonData::CheckKeys(object, {"triggerRange", "radius", "chargeSeconds", "activeSeconds", "recoverySeconds", "warningColor", "counterWarning", "dischargeEffect", "attack"},
            true, context);
        EnemyRobotElectricAttackSettings settings;
        JsonData::ReadPositive(object, "triggerRange", settings.TriggerRange, context);
        JsonData::ReadPositive(object, "radius", settings.Radius, context);
        JsonData::ReadPositive(object, "chargeSeconds", settings.ChargeSeconds, context);
        JsonData::ReadPositive(object, "recoverySeconds", settings.RecoverySeconds, context);
        JsonData::ReadPositive(object, "activeSeconds", settings.ActiveSeconds, context);
        if (settings.ActiveSeconds > settings.RecoverySeconds)
        {
            JsonData::Fail(context + ".activeSeconds", "must not exceed recoverySeconds.");
        }
        JsonData::ReadColor01(object, "warningColor", settings.WarningColor, context);
        CounterWarningSettingsLoader::Read(JsonData::Object(object, "counterWarning", context), settings.CounterWarning,
            context + ".counterWarning");
        JsonData::Read(object, "dischargeEffect", settings.DischargeEffect, context);
        if (settings.DischargeEffect.empty()) JsonData::Fail(context + ".dischargeEffect", "must not be empty.");
        AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), settings.Attack, true, context + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Melee)
        {
            JsonData::Fail(context + ".attack", "must be valid with type Melee.");
        }
        return settings;
    }

    EnemyRobotJumpKickSettings ReadJumpKick(const Json& object, const std::string& context)
    {
        JsonData::CheckKeys(object, {"minRange", "maxRange", "moveDistance", "jumpHeight", "recoverySeconds", "cooldownSeconds",
            "hitForward", "hitHeight", "hitRadius", "counterWarning", "attack"}, true, context);
        EnemyRobotJumpKickSettings settings;
        JsonData::ReadPositive(object, "minRange", settings.MinRange, context);
        JsonData::ReadPositive(object, "maxRange", settings.MaxRange, context);
        JsonData::ReadPositive(object, "moveDistance", settings.MoveDistance, context);
        JsonData::ReadPositive(object, "jumpHeight", settings.JumpHeight, context);
        JsonData::ReadPositive(object, "recoverySeconds", settings.RecoverySeconds, context);
        JsonData::ReadNonNegative(object, "cooldownSeconds", settings.CooldownSeconds, context);
        JsonData::ReadPositive(object, "hitForward", settings.HitForward, context);
        JsonData::ReadPositive(object, "hitHeight", settings.HitHeight, context);
        JsonData::ReadPositive(object, "hitRadius", settings.HitRadius, context);
        if (settings.MinRange >= settings.MaxRange)
        {
            JsonData::Fail(context + ".minRange", "must be less than maxRange.");
        }
        // 一番遠くから跳んでも足が届くこと。
        if (settings.MaxRange > settings.MoveDistance + settings.HitForward + settings.HitRadius)
        {
            JsonData::Fail(context + ".maxRange", "must not exceed moveDistance + hitForward + hitRadius.");
        }
        CounterWarningSettingsLoader::Read(JsonData::Object(object, "counterWarning", context), settings.CounterWarning,
            context + ".counterWarning");
        AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), settings.Attack, true, context + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Melee)
        {
            JsonData::Fail(context + ".attack", "must be valid with type Melee.");
        }
        return settings;
    }

    // 踏み切り、蹴り始め、蹴り終わりが一つずつ、この順に並ぶこと。
    void CheckJumpKickEvents(const EnemyRobotAnimationDefinition& animation, const std::string& context)
    {
        double previousRatio = -1.0;
        for (const char* name : {"Takeoff", "KickStart", "KickEnd"})
        {
            const auto isNamed = [name](const AnimationEventMarker& event) { return event.Name == name; };
            if (std::ranges::count_if(animation.Events, isNamed) != 1)
            {
                JsonData::Fail(context + ".events", std::string("requires exactly one ") + name + ".");
            }
            const double ratio = std::ranges::find_if(animation.Events, isNamed)->ClipRatio;
            if (ratio <= previousRatio)
            {
                JsonData::Fail(context + ".events", "Takeoff, KickStart and KickEnd must be in this order.");
            }
            previousRatio = ratio;
        }
    }

    // 専用の行動が終わりを待つ動作は、素材を持ち、繰り返さないこと。
    void CheckOneShotAnimation(const EnemyRobotAnimationDefinition& animation, const std::string& context)
    {
        if (animation.AnimationFile.empty()) JsonData::Fail(context + ".animationFile", "must not be empty.");
        if (animation.IsLooping) JsonData::Fail(context + ".loop", "must be false.");
    }

    EnemyRobotShootingSettings ReadShooting(const Json& object, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackRange", "retreatDistance", "cooldownSeconds", "aimTolerance",
            "muzzleOffset", "pattern", "attack"}, true, context);
        EnemyRobotShootingSettings settings;
        JsonData::Read(object, "attackRange", settings.AttackRange, context);
        JsonData::Read(object, "retreatDistance", settings.RetreatDistance, context);
        JsonData::Read(object, "cooldownSeconds", settings.CooldownSeconds, context);
        JsonData::Read(object, "aimTolerance", settings.AimTolerance, context);
        JsonData::Read(object, "muzzleOffset", settings.MuzzleOffset, context);
        JsonData::Read(object, "pattern", settings.Pattern, context);
        AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), settings.Attack, true, context + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Ranged)
        {
            JsonData::Fail(context + ".attack", "must be valid with type Ranged.");
        }
        if (settings.AttackRange <= 0.0f || settings.RetreatDistance < 0.0f ||
            settings.RetreatDistance >= settings.AttackRange)
        {
            JsonData::Fail(context, "attackRange must be positive and retreatDistance must be 0 or more and below it.");
        }
        if (settings.CooldownSeconds < 0.0f || settings.AimTolerance < 0.0f)
        {
            JsonData::Fail(context, "cooldownSeconds and aimTolerance must not be negative.");
        }
        if (settings.Pattern.empty())
        {
            JsonData::Fail(context + ".pattern", "must not be empty.");
        }
        return settings;
    }
}

namespace
{
    EnemyRobotParrySettings ReadParry(const Json& document, const std::string& context)
    {
        const std::string parryContext = context + ".parry";
        const Json& object = JsonData::Object(document, "parry", context);
        JsonData::CheckKeys(object, {"requiredCount", "vulnerableSeconds"}, true, parryContext);
        EnemyRobotParrySettings settings;
        JsonData::Read(object, "requiredCount", settings.RequiredCount, parryContext);
        JsonData::ReadPositive(object, "vulnerableSeconds", settings.VulnerableSeconds, parryContext);
        if (settings.RequiredCount < 1)
        {
            JsonData::Fail(parryContext + ".requiredCount", "must be 1 or more.");
        }
        return settings;
    }

    EnemyRobotData DecodeMelee(const Json& document, const std::string& context)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "chaseSeconds", "returnStuckSeconds", "returnArrivalDistance", "returnProgressDistance", "movement", "body", "actionDefaults", "actions", "deathEffect", "rodArcEffect", "rodChargeEffect", "electricAttack", "jumpKick", "parry", "meleeAI", "waiting"},
            true, context);
        EnemyRobotData data = ReadCharacter(document, context);
        JsonData::Read(document, "rodArcEffect", data.RodArcEffect, context);
        JsonData::Read(document, "rodChargeEffect", data.RodChargeEffect, context);
        if (data.RodArcEffect.empty()) JsonData::Fail(context + ".rodArcEffect", "must not be empty.");
        if (data.RodChargeEffect.empty()) JsonData::Fail(context + ".rodChargeEffect", "must not be empty.");
        const std::string attackContext = context + ".electricAttack";
        data.ElectricAttack = ReadElectricAttack(JsonData::Object(document, "electricAttack", context), attackContext);
        data.JumpKick = ReadJumpKick(JsonData::Object(document, "jumpKick", context), context + ".jumpKick");
        data.Parry = ReadParry(document, context);
        if (data.Movement.Gravity >= 0.0f)
        {
            JsonData::Fail(context + ".movement.gravity", "must be negative to land after jumpKick.");
        }
        // 重力に逆らって、ちょうど jumpHeight まで上がる初速。
        data.Movement.JumpVelocity = std::sqrt(-2.0f * data.Movement.Gravity * data.JumpKick.JumpHeight);
        const Json& ai = JsonData::Object(document, "meleeAI", context);
        const std::string aiContext = context + ".meleeAI";
        JsonData::CheckKeys(ai, {"probeDistance", "candidateAngleDegrees", "directionHoldSeconds", "detourTimeoutSeconds", "wallApproachSeconds", "stuckSeconds", "progressDistance", "retrySeconds", "threatIntervalSeconds", "groundProbeHeight", "maxDropHeight"}, true, aiContext);
        JsonData::ReadPositive(ai, "probeDistance", data.MeleeAI.ProbeDistance, aiContext);
        JsonData::ReadPositive(ai, "candidateAngleDegrees", data.MeleeAI.CandidateAngleDegrees, aiContext);
        JsonData::ReadPositive(ai, "directionHoldSeconds", data.MeleeAI.DirectionHoldSeconds, aiContext);
        JsonData::ReadPositive(ai, "detourTimeoutSeconds", data.MeleeAI.DetourTimeoutSeconds, aiContext);
        JsonData::ReadPositive(ai, "wallApproachSeconds", data.MeleeAI.WallApproachSeconds, aiContext);
        JsonData::ReadPositive(ai, "stuckSeconds", data.MeleeAI.StuckSeconds, aiContext);
        JsonData::ReadPositive(ai, "progressDistance", data.MeleeAI.ProgressDistance, aiContext);
        JsonData::ReadPositive(ai, "retrySeconds", data.MeleeAI.RetrySeconds, aiContext);
        JsonData::ReadPositive(ai, "threatIntervalSeconds", data.MeleeAI.ThreatIntervalSeconds, aiContext);
        JsonData::ReadPositive(ai, "groundProbeHeight", data.MeleeAI.GroundProbeHeight, aiContext);
        JsonData::ReadPositive(ai, "maxDropHeight", data.MeleeAI.MaxDropHeight, aiContext);
        if (data.MeleeAI.CandidateAngleDegrees >= 90.0f)
        {
            JsonData::Fail(aiContext + ".candidateAngleDegrees", "must be less than 90.");
        }
        // 歩行の停止位置で放電を始められるようにする。
        if (data.ElectricAttack.TriggerRange <= data.Actions.Walk.StopDistance)
        {
            JsonData::Fail(attackContext + ".triggerRange", "must be greater than actions.Walk.stopDistance.");
        }
        const Json& waiting = JsonData::Object(document, "waiting", context);
        const std::string waitingContext = context + ".waiting";
        JsonData::CheckKeys(waiting, {"orbitRadius", "orbitSpeed", "counterRange", "turnIntervalSeconds"}, true, waitingContext);
        JsonData::ReadPositive(waiting, "orbitRadius", data.Waiting.OrbitRadius, waitingContext);
        JsonData::ReadPositive(waiting, "orbitSpeed", data.Waiting.OrbitSpeed, waitingContext);
        JsonData::ReadPositive(waiting, "counterRange", data.Waiting.CounterRange, waitingContext);
        JsonData::ReadPositive(waiting, "turnIntervalSeconds", data.Waiting.TurnIntervalSeconds, waitingContext);
        // 反撃の範囲で放電を始められ、回る円はその外にあること。
        if (data.Waiting.CounterRange < data.ElectricAttack.TriggerRange)
        {
            JsonData::Fail(waitingContext + ".counterRange", "must not be less than electricAttack.triggerRange.");
        }
        if (data.Waiting.OrbitRadius <= data.Waiting.CounterRange)
        {
            JsonData::Fail(waitingContext + ".orbitRadius", "must be greater than waiting.counterRange.");
        }
        return data;
    }

    EnemyRobotData DecodeRanged(const Json& document, const std::string& context, EnemyRobotShootingSettings& outShooting, bool isFlying = false)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        if (isFlying)
        {
            JsonData::CheckKeys(document,
                {"formatVersion", "maxHealth", "chaseSeconds", "returnStuckSeconds", "returnArrivalDistance", "returnProgressDistance", "movement", "body", "actionDefaults", "actions", "deathEffect", "shooting", "hoverReturnSpeed", "hoverHeightAboveGround", "flightEaseRate", "tilt"}, true, context);
        }
        else
        {
            JsonData::CheckKeys(document,
                {"formatVersion", "maxHealth", "chaseSeconds", "returnStuckSeconds", "returnArrivalDistance", "returnProgressDistance", "movement", "body", "actionDefaults", "actions", "deathEffect", "shooting", "waiting"}, true, context);
        }
        EnemyRobotData data = ReadCharacter(document, context);
        if (isFlying)
        {
            JsonData::ReadPositive(document, "hoverReturnSpeed", data.HoverReturnSpeed, context);
            JsonData::ReadNonNegative(document, "hoverHeightAboveGround", data.HoverHeightAboveGround, context);
            JsonData::ReadPositive(document, "flightEaseRate", data.FlightEaseRate, context);
            const Json& tilt = JsonData::Object(document, "tilt", context);
            const std::string tiltContext = context + ".tilt";
            JsonData::CheckKeys(tilt, {"maxDegrees", "moveDegrees", "degreesPerSecond", "pivotHeight"}, true, tiltContext);
            float maxDegrees = 0.0f;
            float moveDegrees = 0.0f;
            float degreesPerSecond = 0.0f;
            JsonData::ReadPositive(tilt, "maxDegrees", maxDegrees, tiltContext);
            JsonData::ReadPositive(tilt, "moveDegrees", moveDegrees, tiltContext);
            JsonData::ReadPositive(tilt, "degreesPerSecond", degreesPerSecond, tiltContext);
            JsonData::ReadPositive(tilt, "pivotHeight", data.Tilt.PivotHeight, tiltContext);
            if (maxDegrees >= 90.0f || moveDegrees > maxDegrees)
            {
                JsonData::Fail(tiltContext, "maxDegrees must be less than 90 and moveDegrees must not exceed it.");
            }
            data.Tilt.MaxAngle = DirectX::XMConvertToRadians(maxDegrees);
            data.Tilt.MoveAngle = DirectX::XMConvertToRadians(moveDegrees);
            data.Tilt.AngleSpeed = DirectX::XMConvertToRadians(degreesPerSecond);
        }
        outShooting = ReadShooting(JsonData::Object(document, "shooting", context), context + ".shooting");
        if (!isFlying)
        {
            const Json& waiting = JsonData::Object(document, "waiting", context);
            const std::string waitingContext = context + ".waiting";
            JsonData::CheckKeys(waiting, {"orbitRadius", "orbitSpeed"}, true, waitingContext);
            JsonData::ReadPositive(waiting, "orbitRadius", data.Waiting.OrbitRadius, waitingContext);
            JsonData::ReadPositive(waiting, "orbitSpeed", data.Waiting.OrbitSpeed, waitingContext);
            // 回る円は撃てる距離の中にあること。
            if (data.Waiting.OrbitRadius < outShooting.RetreatDistance || data.Waiting.OrbitRadius > outShooting.AttackRange)
            {
                JsonData::Fail(waitingContext + ".orbitRadius", "must be between shooting.retreatDistance and shooting.attackRange.");
            }
        }
        // 停止位置から射撃を始められること。
        if (data.Actions.Walk.StopDistance >= outShooting.AttackRange)
        {
            JsonData::Fail(context + ".shooting.attackRange", "must be greater than actions.Walk.stopDistance.");
        }
        return data;
    }

    EnemyRobotData DecodeBoss(const Json& document, const std::string& context, EnemyRobotShootingSettings& outShooting,
        EnemyRobotBossSettings& outBoss)
    {
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "chaseSeconds", "returnStuckSeconds", "returnArrivalDistance", "returnProgressDistance", "movement", "body", "modelScale", "tint",
            "actionDefaults", "actions", "deathEffect", "shooting", "electricAttack", "parry", "restSeconds"}, true, context);
        EnemyRobotData data = ReadCharacter(document, context);
        JsonData::ReadPositive(document, "modelScale", data.ModelScale, context);
        JsonData::Read(document, "tint", outBoss.Tint, context);
        if (outBoss.Tint.x < 0.0f || outBoss.Tint.y < 0.0f || outBoss.Tint.z < 0.0f)
        {
            JsonData::Fail(context + ".tint", "must not be negative.");
        }
        JsonData::ReadNonNegative(document, "restSeconds", outBoss.RestSeconds, context);
        outShooting = ReadShooting(JsonData::Object(document, "shooting", context), context + ".shooting");
        const std::string attackContext = context + ".electricAttack";
        data.ElectricAttack = ReadElectricAttack(JsonData::Object(document, "electricAttack", context), attackContext);
        data.Parry = ReadParry(document, context);
        // 歩いて止まる位置で放電でき、放電の距離より遠くから撃てること。
        if (data.ElectricAttack.TriggerRange <= data.Actions.Walk.StopDistance)
        {
            JsonData::Fail(attackContext + ".triggerRange", "must be greater than actions.Walk.stopDistance.");
        }
        if (outShooting.AttackRange <= data.ElectricAttack.TriggerRange)
        {
            JsonData::Fail(context + ".shooting.attackRange", "must be greater than electricAttack.triggerRange.");
        }
        return data;
    }

    EnemyRobotAnimationDefinitionSet DecodeAnimations(const Json& document, const std::string& context)
    {
        JsonData::RequireFormatVersion(document, 2, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        EnemyRobotAnimationDefinition defaults;
        ReadAnimation(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animations = JsonData::Object(document, "animations", context);
        const std::string animationsContext = context + ".animations";
        JsonData::CheckKeys(animations, {"Idle", "Walk", "WalkBack", "Run", "Shoot", "ElectricDischarge", "JumpKick", "JumpKickLand", "Damage", "Death"}, true,
            animationsContext);
        EnemyRobotAnimationDefinitionSet result;
        CameraShotPresets shots;
        std::vector<SoundDefinition> sounds;
        std::string error;
        for (const auto& [name, member] : kAnimations)
        {
            EnemyRobotAnimationDefinition& animation = result.*member;
            animation = defaults;
            ReadAnimation(JsonData::Object(animations, name, animationsContext), animation, false,
                animationsContext + "." + name);
            for (const AnimationEventMarker& event : animation.Events)
            {
                const auto kind = CharacterEvent::GetKind(event.Name);
                if (kind == CharacterEvent::Kind::Invalid || kind == CharacterEvent::Kind::Shake) continue;

                const std::string resource(CharacterEvent::Resource(event.Name));
                const std::string path = animationsContext + "." + name + ".events." + event.Name;
                if (kind == CharacterEvent::Kind::Sound)
                {
                    if (sounds.empty() && !SoundDefinitionsLoader::Load(sounds, error)) JsonData::Fail(path, error);
                    const auto sound = std::find_if(sounds.begin(), sounds.end(),
                        [&](const SoundDefinition& entry) { return entry.Name == resource; });
                    if (sound == sounds.end() || sound->Settings.Category == SoundCategory::BGM)
                    {
                        JsonData::Fail(path, "unknown sound effect.");
                    }
                    if (sound->Settings.IsLooping && event.Playback == SoundPlayback::OneShot)
                    {
                        JsonData::Fail(path + ".playback", "OneShot cannot be used with a looping sound.");
                    }
                }
                else if (kind == CharacterEvent::Kind::Particle)
                {
                    ParticleEffectData effect;
                    if (!ParticleEffectLoader::Load(resource, effect, error)) JsonData::Fail(path, error);
                }
                else if (kind == CharacterEvent::Kind::Shot)
                {
                    if (shots.empty() && !CameraShotSettingsLoader::Load(shots, error)) JsonData::Fail(path, error);
                    if (!shots.contains(resource)) JsonData::Fail(path, "unknown camera shot in camera_shots.json.");
                }
            }
        }
        CheckOneShotAnimation(result.ElectricDischarge, animationsContext + ".ElectricDischarge");
        CheckOneShotAnimation(result.JumpKick, animationsContext + ".JumpKick");
        CheckOneShotAnimation(result.JumpKickLand, animationsContext + ".JumpKickLand");
        CheckJumpKickEvents(result.JumpKick, animationsContext + ".JumpKick");
        return result;
    }
}

bool EnemyRobotDataLoader::LoadCharacter(const char* path, EnemyRobotData& outData, std::string& error)
{
    error.clear();
    try
    {
        outData = DecodeMelee(JsonData::LoadAsset(path), path);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::LoadRangedCharacter(
    EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, std::string& error, bool isFlying)
{
    error.clear();
    try
    {
        EnemyRobotShootingSettings shooting;
        const char* path = isFlying ? kFlyingCharacterPath : kRangedCharacterPath;
        EnemyRobotData data = DecodeRanged(JsonData::LoadAsset(path), path, shooting, isFlying);
        // 両方の読み込みが成功してから出力を置き換える。
        outData = std::move(data);
        outShooting = std::move(shooting);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::LoadBossCharacter(EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting,
    EnemyRobotBossSettings& outBoss, std::string& error)
{
    error.clear();
    try
    {
        EnemyRobotShootingSettings shooting;
        EnemyRobotBossSettings boss;
        EnemyRobotData data = DecodeBoss(JsonData::LoadAsset(kBossCharacterPath), kBossCharacterPath, shooting, boss);
        // すべての読み込みが成功してから出力を置き換える。
        outData = std::move(data);
        outShooting = std::move(shooting);
        outBoss = boss;
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error)
{
    error.clear();
    try
    {
        outAnimations = DecodeAnimations(JsonData::LoadAsset(kAnimationPath), kAnimationPath);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

// ===== 書き込み（Debug のみ） =====

#if defined(_DEBUG)
namespace
{
    using OrderedJson = nlohmann::ordered_json;

    // 両方のロボットに共通する項目を書く。各動作は actionDefaults との差分だけを残す。
    void WriteCharacter(OrderedJson& document, const EnemyRobotData& data)
    {
        document["maxHealth"] = data.MaxHealth;
        document["chaseSeconds"] = JsonData::Number(data.ChaseSeconds);
        document["returnStuckSeconds"] = JsonData::Number(data.ReturnStuckSeconds);
        document["returnArrivalDistance"] = JsonData::Number(data.ReturnArrivalDistance);
        document["returnProgressDistance"] = JsonData::Number(data.ReturnProgressDistance);
        CharacterMovementSettingsLoader::Write(document["movement"], data.Movement);
        OrderedJson& body = document["body"];
        body["radius"] = JsonData::Number(data.Body.Radius);
        body["height"] = JsonData::Number(data.Body.Height);
        body["hitFlashSeconds"] = JsonData::Number(data.Body.HitFlashSeconds);
        body["hitFlashColor"] = JsonData::Numbers(data.Body.HitFlashColor);
        const OrderedJson defaults = document["actionDefaults"];
        for (const auto& [name, member] : kActions)
        {
            const EnemyRobotActionSettings& action = data.Actions.*member;
            OrderedJson& entry = document["actions"][name];
            JsonData::WriteDiff(entry, defaults, "detectionRange", JsonData::Number(action.DetectionRange));
            JsonData::WriteDiff(entry, defaults, "stopDistance", JsonData::Number(action.StopDistance));
            JsonData::WriteDiff(entry, defaults, "maxSpeed", JsonData::Number(action.MaxSpeed));
            JsonData::WriteDiff(entry, defaults, "turnSpeed", JsonData::Number(action.TurnSpeed));
        }
    }

    void WriteShooting(OrderedJson& object, const EnemyRobotShootingSettings& shooting)
    {
        object["attackRange"] = JsonData::Number(shooting.AttackRange);
        object["retreatDistance"] = JsonData::Number(shooting.RetreatDistance);
        object["cooldownSeconds"] = JsonData::Number(shooting.CooldownSeconds);
        object["aimTolerance"] = JsonData::Number(shooting.AimTolerance);
        object["muzzleOffset"] = JsonData::Numbers(shooting.MuzzleOffset);
        object["pattern"] = shooting.Pattern;
        AttackSettingsLoader::Write(object["attack"], shooting.Attack);
    }

    void WriteElectricAttack(OrderedJson& electric, const EnemyRobotElectricAttackSettings& attack)
    {
        electric["triggerRange"] = JsonData::Number(attack.TriggerRange);
        electric["radius"] = JsonData::Number(attack.Radius);
        electric["chargeSeconds"] = JsonData::Number(attack.ChargeSeconds);
        electric["activeSeconds"] = JsonData::Number(attack.ActiveSeconds);
        electric["recoverySeconds"] = JsonData::Number(attack.RecoverySeconds);
        electric["warningColor"] = JsonData::Numbers(attack.WarningColor);
        CounterWarningSettingsLoader::Write(electric["counterWarning"], attack.CounterWarning);
        AttackSettingsLoader::Write(electric["attack"], attack.Attack);
    }

    void WriteJumpKick(OrderedJson& kick, const EnemyRobotJumpKickSettings& settings)
    {
        kick["minRange"] = JsonData::Number(settings.MinRange);
        kick["maxRange"] = JsonData::Number(settings.MaxRange);
        kick["moveDistance"] = JsonData::Number(settings.MoveDistance);
        kick["jumpHeight"] = JsonData::Number(settings.JumpHeight);
        kick["recoverySeconds"] = JsonData::Number(settings.RecoverySeconds);
        kick["cooldownSeconds"] = JsonData::Number(settings.CooldownSeconds);
        kick["hitForward"] = JsonData::Number(settings.HitForward);
        kick["hitHeight"] = JsonData::Number(settings.HitHeight);
        kick["hitRadius"] = JsonData::Number(settings.HitRadius);
        CounterWarningSettingsLoader::Write(kick["counterWarning"], settings.CounterWarning);
        AttackSettingsLoader::Write(kick["attack"], settings.Attack);
    }

    void WriteParry(OrderedJson& parry, const EnemyRobotParrySettings& settings)
    {
        parry["requiredCount"] = settings.RequiredCount;
        parry["vulnerableSeconds"] = JsonData::Number(settings.VulnerableSeconds);
    }

    // ファイルは度。ラジアンから戻した端数（29.999998 など）を残さない。
    double Degrees(float radians)
    {
        return std::round(static_cast<double>(DirectX::XMConvertToDegrees(radians)) * 1000.0) / 1000.0;
    }
}

bool EnemyRobotDataLoader::SaveCharacter(const EnemyRobotData& data, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        WriteCharacter(document, data);
        WriteElectricAttack(document["electricAttack"], data.ElectricAttack);
        WriteJumpKick(document["jumpKick"], data.JumpKick);
        WriteParry(document["parry"], data.Parry);
        DecodeMelee(document, kCharacterPath);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::SaveRangedCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kRangedCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        WriteCharacter(document, data);
        WriteShooting(document["shooting"], shooting);
        EnemyRobotShootingSettings checked;
        DecodeRanged(document, kRangedCharacterPath, checked);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::SaveFlyingCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kFlyingCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        WriteCharacter(document, data);
        WriteShooting(document["shooting"], shooting);
        document["hoverReturnSpeed"] = JsonData::Number(data.HoverReturnSpeed);
        document["hoverHeightAboveGround"] = JsonData::Number(data.HoverHeightAboveGround);
        document["flightEaseRate"] = JsonData::Number(data.FlightEaseRate);
        OrderedJson& tilt = document["tilt"];
        tilt["maxDegrees"] = Degrees(data.Tilt.MaxAngle);
        tilt["moveDegrees"] = Degrees(data.Tilt.MoveAngle);
        tilt["degreesPerSecond"] = Degrees(data.Tilt.AngleSpeed);
        tilt["pivotHeight"] = JsonData::Number(data.Tilt.PivotHeight);
        EnemyRobotShootingSettings checked;
        DecodeRanged(document, kFlyingCharacterPath, checked, true);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::SaveBossCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting,
    const EnemyRobotBossSettings& boss, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kBossCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        WriteCharacter(document, data);
        WriteShooting(document["shooting"], shooting);
        WriteElectricAttack(document["electricAttack"], data.ElectricAttack);
        WriteParry(document["parry"], data.Parry);
        document["modelScale"] = JsonData::Number(data.ModelScale);
        document["tint"] = JsonData::Numbers(boss.Tint);
        document["restSeconds"] = JsonData::Number(boss.RestSeconds);
        EnemyRobotShootingSettings checkedShooting;
        EnemyRobotBossSettings checkedBoss;
        DecodeBoss(document, kBossCharacterPath, checkedShooting, checkedBoss);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::SaveAnimations(const EnemyRobotAnimationDefinitionSet& animations, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kAnimationPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        const OrderedJson defaults = document["defaults"];
        for (const auto& [name, member] : kAnimations)
        {
            const EnemyRobotAnimationDefinition& animation = animations.*member;
            OrderedJson& entry = document["animations"][name];
            JsonData::WriteDiff(entry, defaults, "animationFile", animation.AnimationFile);
            JsonData::WriteDiff(entry, defaults, "loop", animation.IsLooping);
            JsonData::WriteDiff(entry, defaults, "playbackSpeed", JsonData::Number(animation.PlaybackSpeed));
            JsonData::WriteDiff(entry, defaults, "blendSeconds", JsonData::Number(animation.BlendSeconds));
            OrderedJson events = OrderedJson::array();
            for (const AnimationEventMarker& event : animation.Events)
            {
                events.push_back({{"atClipRatio", JsonData::Number(static_cast<float>(event.ClipRatio))}, {"name", event.Name},
                    {"repeat", (event.Repeat == AnimationEventRepeat::Once) ? "once" : "eachLoop"}});
                if (event.Playback == SoundPlayback::OneShot) events.back()["playback"] = "OneShot";
                if (event.Playback == SoundPlayback::UntilAnimationEnd) events.back()["playback"] = "UntilAnimationEnd";
            }
            JsonData::WriteDiff(entry, defaults, "events", events);
        }
        DecodeAnimations(document, kAnimationPath);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif
