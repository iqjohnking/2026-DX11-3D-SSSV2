#include "Object/Character/Lucian/Data/LucianDataLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Audio/SoundDefinitionsLoader.h"
#include "Camera/CameraInteractionSettingsLoader.h"

#include "Collision/AttackSettingsLoader.h"

#include "File/JsonData.h"

#include "Graphics/Particles/ParticleEffectPresets.h"

#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"
#if defined(_DEBUG)
#include "File/JsonFile.h"

#include "File/AssetPath.h"
#endif

namespace
{
    using Json = nlohmann::json;
    // lucian_animations.json の形式。2 で混合時間を遷移設定へ移した。
    constexpr int kFormatVersion = 3;
    constexpr int kCharacterFormatVersion = 11;
    constexpr int kLegacyCharacterFormatVersion = 10;

    using LucianActionTable::kActionSettings;
    using LucianActionTable::kAnimations;

    // 動作が要求する再生方法。requireAll は phaseDefaults 用。
    void ReadPlayback(const Json& object, LucianPlaybackSettings& playback, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"playbackSpeed", "startClipRatio", "holdClipRatio"},
            isAllRequired, context);
        JsonData::Read(object, "playbackSpeed", playback.PlaybackSpeed, context);
        JsonData::Read(object, "startClipRatio", playback.StartClipRatio, context);
        JsonData::Read(object, "holdClipRatio", playback.StopClipRatio, context);
        if (!playback.IsValid())
        {
            JsonData::Fail(context, "playbackSpeed must be positive, and startClipRatio must be less than holdClipRatio within 0 to 1.");
        }
    }

    void ReadPhaseValues(Json object, LucianActionPhaseSettings& phase, bool isAllRequired, const std::string& context)
    {
        // 旧設定に残っている収刀の移動キャンセル値は使わない。
        object.erase("moveCancelTailSeconds");
        JsonData::Read(object, "spinLeanDegrees", phase.SpinLeanDegrees, context);
        if (!phase.IsSpinLeanDegreesValid())
        {
            JsonData::Fail(context + ".spinLeanDegrees", "expected an angle between zero and a right angle.");
        }
        object.erase("spinLeanDegrees");
        JsonData::CheckKeys(object, {"durationSeconds", "allowLedgeFall", "forwardDistance",
            "moveStartClipRatio", "moveEndClipRatio", "riseHeight", "fallSpeed", "spinTurns", "playback"}, isAllRequired, context);
        JsonData::Read(object, "durationSeconds", phase.DurationSeconds, context);
        JsonData::Read(object, "allowLedgeFall", phase.IsLedgeFallAllowed, context);
        JsonData::Read(object, "forwardDistance", phase.ForwardDistance, context);
        JsonData::Read(object, "moveStartClipRatio", phase.MoveStartClipRatio, context);
        JsonData::Read(object, "moveEndClipRatio", phase.MoveEndClipRatio, context);
        JsonData::Read(object, "riseHeight", phase.RiseHeight, context);
        JsonData::Read(object, "fallSpeed", phase.FallSpeed, context);
        JsonData::Read(object, "spinTurns", phase.SpinTurns, context);
        if (object.contains("playback"))
        {
            ReadPlayback(JsonData::Object(object, "playback", context), phase.Playback, isAllRequired, context + ".playback");
        }
    }

    void ReadActionEvents(const Json& object, LucianActionSettings& actionSettings, const std::string& context)
    {
        if (!object.contains("events")) return;

        const Json& events = object["events"];
        const std::string eventsContext = context + ".events";
        if (!events.is_array())
        {
            JsonData::Fail(eventsContext, "expected an array.");
        }
        actionSettings.Events.clear();
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const Json& entry = events[i];
            const std::string entryContext = eventsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"name", "phase", "atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio", "repeat", "offset", "attach", "lingerSeconds"}, false, entryContext);
            if (!entry.contains("name"))
            {
                JsonData::Fail(entryContext + ".name", "is required.");
            }
            LucianActionEventDefinition event;
            JsonData::Read(entry, "name", event.Name, entryContext);
            constexpr const char* timeKeys[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            int count = 0;
            for (int index = 0; index < 4; ++index)
            {
                if (!entry.contains(timeKeys[index]))
                {
                    continue;
                }
                ++count;
                event.TimeBasis = static_cast<LucianEventTime>(index);
                JsonData::Read(entry, timeKeys[index], event.Time, entryContext);
            }
            if (count != 1)
            {
                JsonData::Fail(entryContext, "requires exactly one of atActionRatio, atPhaseRatio, atPhaseSeconds or atClipRatio.");
            }
            const bool isActionRatio = event.TimeBasis == LucianEventTime::ActionRatio;
            if (isActionRatio == entry.contains("phase"))
            {
                JsonData::Fail(entryContext + ".phase", "must be omitted for atActionRatio and is required for other time bases.");
            }
            const bool isClipRatio = event.TimeBasis == LucianEventTime::ClipRatio;
            if (isClipRatio != entry.contains("repeat"))
            {
                JsonData::Fail(entryContext + ".repeat", "is required only for atClipRatio (once or eachLoop).");
            }
            JsonData::ReadEnum(entry, "repeat", event.Repeat, {{"once", LucianEventRepeat::Once}, {"eachLoop", LucianEventRepeat::EachLoop}}, entryContext);
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect)
            {
                if (!entry.contains("offset"))
                {
                    JsonData::Fail(entryContext + ".offset", "is required for Effect events.");
                }
                JsonData::Read(entry, "offset", event.Offset, entryContext);
                JsonData::ReadEnum(entry, "attach", event.Attach, {{"Character", LucianEffectAttach::Character}, {"Sword", LucianEffectAttach::Sword}}, entryContext);
                JsonData::ReadNonNegative(entry, "lingerSeconds", event.LingerSeconds, entryContext);
            }
            else
            {
                for (const char* effectOnlyKey : {"offset", "attach", "lingerSeconds"})
                {
                    if (entry.contains(effectOnlyKey))
                    {
                        JsonData::Fail(entryContext + "." + effectOnlyKey, "is only valid for Effect events.");
                    }
                }
            }
            if (entry.contains("phase"))
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, entryContext);
                event.Phase = phase;
            }
            actionSettings.Events.push_back(event);
        }
    }

    // 接続規則の入力名。JSON の input に書く。
    constexpr std::pair<const char*, LucianTransitionInput> kTransitionInputs[] =
    {
        {"attackPressed", LucianTransitionInput::LightAttackPressed},
        {"attackHeld", LucianTransitionInput::LightAttackHeld},
        {"heavyAttackPressed", LucianTransitionInput::HeavyAttackPressed},
        {"jumpPressed", LucianTransitionInput::JumpPressed},
        {"jumpHeld", LucianTransitionInput::JumpHeld},
        {"dashPressed", LucianTransitionInput::DashPressed},
        {"justEvadeSucceeded", LucianTransitionInput::JustEvadeSucceeded},
        {"move", LucianTransitionInput::Move},
    };

    // 接続規則の一覧を読む。検証は段階を読み終えた後に行う（通常状態の規則は時間の範囲を持たない）。
    void ReadTransitions(const Json& object, const char* key, std::vector<LucianTransitionRule>& rules, const std::string& context)
    {
        if (!object.contains(key)) return;

        const Json& entries = object[key];
        const std::string listContext = context + "." + key;
        if (!entries.is_array())
        {
            JsonData::Fail(listContext, "expected an array.");
        }
        rules.clear();
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            const Json& entry = entries[i];
            const std::string entryContext = listContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"input", "target", "phase", "startPhaseRatio", "endPhaseRatio", "startActionRatio",
                "endActionRatio", "isEndExclusive", "grounded", "hasDirection", "bufferSeconds", "holdSeconds"}, false, entryContext);
            for (const char* required : {"input", "target"})
            {
                if (!entry.contains(required))
                {
                    JsonData::Fail(entryContext + "." + required, "is required.");
                }
            }
            LucianTransitionRule rule;
            std::string inputName;
            JsonData::Read(entry, "input", inputName, entryContext);
            bool isInputFound = false;
            for (const auto& [name, input] : kTransitionInputs)
            {
                if (inputName == name)
                {
                    rule.Input = input;
                    isInputFound = true;
                }
            }
            if (!isInputFound)
            {
                JsonData::Fail(entryContext + ".input", "unknown input \"" + inputName + "\".");
            }
            std::string targetName;
            JsonData::Read(entry, "target", targetName, entryContext);
            rule.Target = LucianActionTable::FindActionStateByName(targetName);
            if (rule.Target == LucianActionState::Count)
            {
                JsonData::Fail(entryContext + ".target", "unknown action \"" + targetName + "\".");
            }
            // phase を書けばその段階の比率、書かなければ動作全体の比率で範囲を書く。省略時は全体（0～1）。
            const bool isPhasePresent = entry.contains("phase");
            const char* startKey = isPhasePresent ? "startPhaseRatio" : "startActionRatio";
            const char* endKey = isPhasePresent ? "endPhaseRatio" : "endActionRatio";
            for (const char* ratioKey : {"startPhaseRatio", "endPhaseRatio", "startActionRatio", "endActionRatio"})
            {
                if (std::string_view(ratioKey) == startKey || std::string_view(ratioKey) == endKey || !entry.contains(ratioKey))
                {
                    continue;
                }
                JsonData::Fail(entryContext + "." + ratioKey, isPhasePresent ? "is not used with phase; use startPhaseRatio and endPhaseRatio." :
                    "requires phase; without phase use startActionRatio and endActionRatio.");
            }
            if (isPhasePresent)
            {
                LucianPhase phase = LucianPhase::Main;
                JsonData::ReadEnum(entry, "phase", phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, entryContext);
                rule.Window.Phase = phase;
            }
            JsonData::Read(entry, startKey, rule.Window.StartRatio, entryContext);
            JsonData::Read(entry, endKey, rule.Window.EndRatio, entryContext);
            JsonData::Read(entry, "isEndExclusive", rule.Window.IsEndExclusive, entryContext);
            if (entry.contains("grounded"))
            {
                bool isGrounded = false;
                JsonData::Read(entry, "grounded", isGrounded, entryContext);
                rule.IsGrounded = isGrounded;
            }
            if (entry.contains("hasDirection"))
            {
                bool hasDirection = false;
                JsonData::Read(entry, "hasDirection", hasDirection, entryContext);
                rule.HasDirection = hasDirection;
            }
            JsonData::Read(entry, "bufferSeconds", rule.BufferSeconds, entryContext);
            JsonData::Read(entry, "holdSeconds", rule.HoldSeconds, entryContext);
            rules.push_back(rule);
        }
    }

    // 規則の検証。失敗したら、その行の位置と理由を返す。
    void ValidateTransitions(const std::vector<LucianTransitionRule>& rules, const std::vector<LucianActionPhaseSettings>* phases,
        const std::string& listContext)
    {
        for (std::size_t i = 0; i < rules.size(); ++i)
        {
            if (!rules[i].IsValid(phases))
            {
                JsonData::Fail(listContext + "[" + std::to_string(i) + "]", phases ?
                    "invalid target, input or range; bufferSeconds is only for pressed inputs, holdSeconds only for held inputs, "
                    "startActionRatio needs every phase to be timed, and indefinite phases only allow the full phase." :
                    "invalid target or input; free transitions have no phase or ratio range, bufferSeconds is only for pressed "
                    "inputs and holdSeconds only for held inputs.");
            }
        }
    }

    // 溜め段階を放したときの攻撃。各段階は動作の attack からの差分だけを書く。
    void ReadChargeLevels(const Json& object, LucianActionSettings& actionSettings, const std::string& context)
    {
        if (!object.contains("chargeLevels")) return;

        const Json& levels = object["chargeLevels"];
        const std::string levelsContext = context + ".chargeLevels";
        if (!levels.is_array())
        {
            JsonData::Fail(levelsContext, "expected an array.");
        }
        actionSettings.ChargeLevels.clear();
        for (std::size_t i = 0; i < levels.size(); ++i)
        {
            const Json& entry = levels[i];
            const std::string entryContext = levelsContext + "[" + std::to_string(i) + "]";
            JsonData::CheckKeys(entry, {"minSeconds", "attack", "rushSpeed", "rushMaxDistance", "rushStopDistance", "rushEffect"}, false, entryContext);
            LucianChargeLevelSettings level;
            level.Attack = actionSettings.Attack;
            JsonData::Read(entry, "minSeconds", level.MinSeconds, entryContext);
            JsonData::ReadNonNegative(entry, "rushSpeed", level.RushSpeed, entryContext);
            JsonData::ReadNonNegative(entry, "rushMaxDistance", level.RushMaxDistance, entryContext);
            JsonData::ReadNonNegative(entry, "rushStopDistance", level.RushStopDistance, entryContext);
            JsonData::Read(entry, "rushEffect", level.RushEffect, entryContext);
            const float previousMinSeconds = (actionSettings.ChargeLevels.empty()) ? 0.0f : actionSettings.ChargeLevels.back().MinSeconds;
            if (!(level.MinSeconds > previousMinSeconds))
            {
                JsonData::Fail(entryContext + ".minSeconds", "must be greater than 0 and the previous level.");
            }
            AttackSettingsLoader::Read(JsonData::Object(entry, "attack", entryContext), level.Attack, false, entryContext + ".attack");
            if (!level.Attack.IsValid())
            {
                JsonData::Fail(entryContext + ".attack", "contains values outside the allowed ranges.");
            }
            actionSettings.ChargeLevels.push_back(level);
        }
    }

    // requireAll は defaults 用。各動作は差分だけを書く。
    void ReadActionSettings(const Json& object, LucianActionSettings& actionSettings, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"attackHitboxRadius", "attack", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale",
            "accelerationSeconds", "decelerationSeconds", "plantSeconds", "minDurationSeconds", "dashAttackDistance", "cooldownSeconds",
            "timeoutSeconds", "directionMemorySeconds", "rootMotionDelaySeconds",
            "directionDot", "turnSeconds",
            "jumpVelocity", "jumpGraceSeconds", "hopDecay", "events", "transitions", "chargeLevels"}, isAllRequired, context);
        JsonData::Read(object, "attackHitboxRadius", actionSettings.AttackHitboxRadius, context);
        if (object.contains("attack"))
        {
            AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), actionSettings.Attack, isAllRequired, context + ".attack");
        }
        JsonData::Read(object, "startSpeed", actionSettings.StartSpeed, context);
        JsonData::Read(object, "maxSpeed", actionSettings.MaxSpeed, context);
        JsonData::Read(object, "acceleration", actionSettings.Acceleration, context);
        JsonData::Read(object, "deceleration", actionSettings.Deceleration, context);
        JsonData::Read(object, "turnDegreesPerSecond", actionSettings.TurnDegreesPerSecond, context);
        JsonData::Read(object, "minimumTurnSpeedScale", actionSettings.MinimumTurnSpeedScale, context);
        JsonData::Read(object, "accelerationSeconds", actionSettings.AccelerationSeconds, context);
        JsonData::Read(object, "decelerationSeconds", actionSettings.DecelerationSeconds, context);
        JsonData::ReadNonNegative(object, "plantSeconds", actionSettings.PlantSeconds, context);
        JsonData::ReadNonNegative(object, "minDurationSeconds", actionSettings.MinDurationSeconds, context);
        JsonData::ReadNonNegative(object, "dashAttackDistance", actionSettings.DashAttackDistance, context);
        JsonData::ReadNonNegative(object, "cooldownSeconds", actionSettings.CooldownSeconds, context);
        JsonData::Read(object, "timeoutSeconds", actionSettings.TimeoutSeconds, context);
        JsonData::Read(object, "directionMemorySeconds", actionSettings.DirectionMemorySeconds, context);
        JsonData::Read(object, "rootMotionDelaySeconds", actionSettings.RootMotionDelaySeconds, context);
        JsonData::Read(object, "directionDot", actionSettings.DirectionDot, context);
        JsonData::Read(object, "turnSeconds", actionSettings.TurnSeconds, context);
        JsonData::Read(object, "jumpVelocity", actionSettings.JumpVelocity, context);
        JsonData::ReadNonNegative(object, "jumpGraceSeconds", actionSettings.JumpGraceSeconds, context);
        JsonData::Read(object, "hopDecay", actionSettings.HopDecay, context);
        ReadActionEvents(object, actionSettings, context);
        ReadTransitions(object, "transitions", actionSettings.Transitions, context);
        ReadChargeLevels(object, actionSettings, context);
    }

    void ReadCameraShots(const Json& document, LucianActionSettingsSet& result, const std::string& context)
    {
        const Json& shots = JsonData::Object(document, "cameraShots", context);
        const std::string shotsContext = context + ".cameraShots";
        constexpr std::array kShotKeys = {"positionOffset", "lookAtOffset", "armLengthOffset", "fieldOfViewOffsetDegrees",
            "yawOffsetDegrees", "pitchOffsetDegrees", "blendInSeconds", "blendOutSeconds",
            "holdSeconds", "holdUntilActionEnd", "holdThroughRun"};
        const std::span<const char* const> requiredKeys = std::span(kShotKeys).first<8>();
        for (const auto& [name, entry] : shots.items())
        {
            const std::string shotContext = shotsContext + "." + name;
            JsonData::CheckKeys(entry, kShotKeys, false, shotContext);
            for (const char* key : requiredKeys)
            {
                if (!entry.contains(key))
                {
                    JsonData::Fail(shotContext, std::string("\"") + key + "\" is missing.");
                }
            }
            LucianCameraShotSettings shot;
            JsonData::Read(entry, "positionOffset", shot.Offset.Position, shotContext);
            JsonData::Read(entry, "lookAtOffset", shot.Offset.LookAt, shotContext);
            JsonData::Read(entry, "armLengthOffset", shot.Offset.ArmLength, shotContext);
            JsonData::Read(entry, "fieldOfViewOffsetDegrees", shot.Offset.FieldOfViewDegrees, shotContext);
            JsonData::Read(entry, "yawOffsetDegrees", shot.Offset.YawDegrees, shotContext);
            JsonData::Read(entry, "pitchOffsetDegrees", shot.Offset.PitchDegrees, shotContext);
            JsonData::ReadNonNegative(entry, "blendInSeconds", shot.BlendInSeconds, shotContext);
            JsonData::Read(entry, "holdUntilActionEnd", shot.IsHeldUntilActionEnd, shotContext);
            JsonData::Read(entry, "holdThroughRun", shot.IsHeldThroughRun, shotContext);
            const bool isTimed = !shot.IsHeldUntilActionEnd && !shot.IsHeldThroughRun;
            if (isTimed && !entry.contains("holdSeconds"))
            {
                JsonData::Fail(shotContext, "\"holdSeconds\" is missing.");
            }
            float holdSeconds = 0.0f;
            JsonData::ReadNonNegative(entry, "holdSeconds", holdSeconds, shotContext);
            if (isTimed)
            {
                shot.HoldSeconds = holdSeconds;
            }
            JsonData::ReadNonNegative(entry, "blendOutSeconds", shot.BlendOutSeconds, shotContext);
            if (std::abs(shot.Offset.FieldOfViewDegrees) >= 170.0f)
            {
                JsonData::Fail(shotContext + ".fieldOfViewOffsetDegrees", "must be between -170 and 170.");
            }
            if (std::abs(shot.Offset.PitchDegrees) >= 89.0f)
            {
                JsonData::Fail(shotContext + ".pitchOffsetDegrees", "must be between -89 and 89.");
            }
            result.CameraShots[name] = shot;
        }
    }

    void ReadJustEvadeAttackLift(const Json& object, bool isLegacy, float durationSeconds,
        LucianJustEvadeAttackSettings& lift, const std::string& context)
    {
        const char* fallKey = isLegacy ? "enemyHoldSeconds" : "enemyFallSeconds";
        JsonData::CheckKeys(object, {"radius", "verticalRange", "riseHeight", "riseSeconds", "invisibleSeconds", fallKey}, true, context);
        JsonData::ReadPositive(object, "radius", lift.Radius, context);
        JsonData::ReadPositive(object, "verticalRange", lift.VerticalRange, context);
        JsonData::ReadPositive(object, "riseHeight", lift.RiseHeight, context);
        JsonData::ReadPositive(object, "riseSeconds", lift.RiseSeconds, context);
        JsonData::ReadPositive(object, "invisibleSeconds", lift.InvisibleSeconds, context);
        JsonData::ReadNonNegative(object, fallKey, lift.EnemyFallSeconds, context);
        if (isLegacy)
        {
            lift.EnemyFallSeconds += durationSeconds;
        }
        if (lift.RiseSeconds > durationSeconds)
        {
            JsonData::Fail(context + ".riseSeconds", "must not exceed the counterattack duration.");
        }
        if (lift.InvisibleSeconds > durationSeconds)
        {
            JsonData::Fail(context + ".invisibleSeconds", "must not exceed the counterattack duration.");
        }
        if (!std::isfinite(lift.EnemyFallSeconds) || lift.EnemyFallSeconds < lift.RiseSeconds)
        {
            JsonData::Fail(context + "." + fallKey, "the enemy must finish rising before falling.");
        }
    }

    LucianActionSettingsSet ReadActionSettingsSet(const Json& document, const Json& legacyCounter, const std::string& context)
    {
        LucianActionSettings defaults;
        ReadActionSettings(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
        const Json& actionsJson = JsonData::Object(document, "actions", context);
        const std::string actionsJsonContext = context + ".actions";
        JsonData::CheckKeys(actionsJson, LucianActionTable::kActionSettingsNames, true, actionsJsonContext);
        LucianActionPhaseSettings phaseDefaults;
        ReadPhaseValues(JsonData::Object(document, "phaseDefaults", context), phaseDefaults, true, context + ".phaseDefaults");
        LucianActionSettingsSet result;
        for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
        {
            const char* name = row.Name;
            const LucianActionTable::SettingsMember member = row.Settings;
            LucianActionSettings& actionSettings = result.*member;
            actionSettings = defaults;
            const std::string actionContext = actionsJsonContext + "." + name;
            Json entry = JsonData::Object(actionsJson, name, actionsJsonContext);
            if (!entry.contains("phases") || !entry["phases"].is_array() || entry["phases"].empty())
            {
                JsonData::Fail(actionContext + ".phases", "expected a non-empty array.");
            }
            for (std::size_t index = 0; index < entry["phases"].size(); ++index)
            {
                Json phaseJson = entry["phases"][index];
                const std::string phaseContext = actionContext + ".phases[" + std::to_string(index) + "]";
                JsonData::RequireObject(phaseJson, phaseContext);
                for (const char* key : {"name", "animation", "end"})
                {
                    if (!phaseJson.contains(key))
                    {
                        JsonData::Fail(phaseContext + "." + key, "is required.");
                    }
                }
                LucianActionPhaseSettings phase = phaseDefaults;
                JsonData::ReadEnum(phaseJson, "name", phase.Phase, {{"Main", LucianPhase::Main}, {"Recovery", LucianPhase::Recovery},
                    {"Rise", LucianPhase::Rise}, {"Hover", LucianPhase::Hover}, {"Fall", LucianPhase::Fall}, {"Landing", LucianPhase::Landing},
                    {"Charge", LucianPhase::Charge}}, phaseContext);
                std::string animationName;
                JsonData::Read(phaseJson, "animation", animationName, phaseContext);
                phase.Animation = LucianAnimationState::Count;
                for (std::size_t i = 0; i < std::size(kAnimations); ++i)
                {
                    if (animationName == kAnimations[i].Name)
                    {
                        phase.Animation = static_cast<LucianAnimationState>(i);
                    }
                }
                if (phase.Animation == LucianAnimationState::Count)
                {
                    JsonData::Fail(phaseContext + ".animation", "unknown animation.");
                }
                JsonData::ReadEnum(phaseJson, "end", phase.End, {{"Animation", LucianPhaseEnd::Animation}, {"Time", LucianPhaseEnd::Time},
                    {"Input", LucianPhaseEnd::Input}, {"Grounded", LucianPhaseEnd::Grounded}, {"TimeAndHold", LucianPhaseEnd::TimeAndStop},
                    {"Hold", LucianPhaseEnd::Hold}, {"SlowMotion", LucianPhaseEnd::SlowMotion}}, phaseContext);
                phaseJson.erase("name"); phaseJson.erase("animation"); phaseJson.erase("end");
                ReadPhaseValues(std::move(phaseJson), phase, false, phaseContext);
                if (!phase.IsValid())
                {
                    JsonData::Fail(phaseContext, "invalid duration, movement range or playback.");
                }
                actionSettings.Phases.push_back(phase);
            }
            entry.erase("phases");
            if (member == &LucianActionSettingsSet::JustEvadeAttack)
            {
                const float durationSeconds = actionSettings.Phases.front().DurationSeconds;
                if (legacyCounter.is_null())
                {
                    const Json& lift = JsonData::Object(entry, "lift", actionContext);
                    ReadJustEvadeAttackLift(lift, false, durationSeconds, result.JustEvadeAttackLift, actionContext + ".lift");
                    entry.erase("lift");
                }
                else
                {
                    ReadJustEvadeAttackLift(legacyCounter, true, durationSeconds, result.JustEvadeAttackLift, context + ".justEvadeAttack");
                }
            }
            ReadActionSettings(entry, actionSettings, false, actionContext);
            if (member == &LucianActionSettingsSet::JustEvadeAttack && actionSettings.Attack.Strength != HitStrength::Light)
            {
                JsonData::Fail(actionContext + ".attack.strength", "must be Light for the lift attack.");
            }
            if (member == &LucianActionSettingsSet::DashForward || member == &LucianActionSettingsSet::DashBackward ||
                member == &LucianActionSettingsSet::AirDashForward || member == &LucianActionSettingsSet::AirDashBackward)
            {
                if (actionSettings.MinDurationSeconds > actionSettings.Phases.front().DurationSeconds)
                {
                    JsonData::Fail(actionContext + ".minDurationSeconds", "must not exceed phases[0].durationSeconds.");
                }
                if (actionSettings.PlantSeconds + actionSettings.AccelerationSeconds > actionSettings.MinDurationSeconds)
                {
                    JsonData::Fail(actionContext + ".plantSeconds", "plantSeconds + accelerationSeconds must not exceed minDurationSeconds.");
                }
            }
            for (std::size_t i = 0; i < actionSettings.Events.size(); ++i)
            {
                if (!actionSettings.Events[i].IsValid(actionSettings.Phases))
                {
                    JsonData::Fail(actionContext + ".events[" + std::to_string(i) + "]",
                        "invalid name, phase or time basis; ratios require fixed durations, clip positions must be in the playback range, and phase seconds must be nonnegative.");
                }
            }
            ValidateTransitions(actionSettings.Transitions, &actionSettings.Phases, actionContext + ".transitions");
            const bool isHoldPhasePresent = std::any_of(actionSettings.Phases.begin(), actionSettings.Phases.end(),
                [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
            if (!actionSettings.ChargeLevels.empty() && !isHoldPhasePresent)
            {
                JsonData::Fail(actionContext + ".chargeLevels", "requires a phase that ends with Hold.");
            }
        }
        ReadTransitions(document, "freeTransitions", result.FreeTransitions, context);
        ValidateTransitions(result.FreeTransitions, nullptr, context + ".freeTransitions");
        ReadCameraShots(document, result, context);
        if (!result.IsValid())
        {
            JsonData::Fail(actionsJsonContext, "contains values outside the allowed ranges; transitions are only allowed on actions that decide their own end.");
        }
        std::string eventError;
        if (!LucianDataLoader::ValidateEventResources(result, eventError))
        {
            JsonData::Fail(actionsJsonContext, eventError);
        }
        return result;
    }

    BoneSpringSettings DecodeBoneSpring(const Json& object, const std::string& context)
    {
        BoneSpringSettings settings;
        JsonData::CheckKeys(object, {"stiffness", "dampingRatePerSecond", "inertia", "maxDegrees"}, true, context);
        JsonData::ReadPositive(object, "stiffness", settings.Stiffness, context);
        JsonData::ReadNonNegative(object, "dampingRatePerSecond", settings.DampingRatePerSecond, context);
        JsonData::ReadNonNegative(object, "inertia", settings.Inertia, context);
        JsonData::ReadPositive(object, "maxDegrees", settings.MaxDegrees, context);
        if (settings.MaxDegrees >= 90.0f)
        {
            JsonData::Fail(context + ".maxDegrees", "must be less than 90.");
        }
        return settings;
    }

    LucianSwordSlashSettings DecodeSwordSlashes(const Json& slashes, const std::string& slashesContext)
    {
        JsonData::CheckKeys(slashes, {"count", "minRadius", "maxRadius", "minHeight", "maxHeight", "minSeconds", "maxSeconds", "arcDegrees", "patterns"}, true, slashesContext);
        LucianSwordSlashSettings slashSettings;
        JsonData::Read(slashes, "count", slashSettings.Count, slashesContext);
        JsonData::ReadPositive(slashes, "minRadius", slashSettings.MinRadius, slashesContext);
        JsonData::ReadPositive(slashes, "maxRadius", slashSettings.MaxRadius, slashesContext);
        JsonData::Read(slashes, "minHeight", slashSettings.MinHeight, slashesContext);
        JsonData::Read(slashes, "maxHeight", slashSettings.MaxHeight, slashesContext);
        JsonData::ReadPositive(slashes, "minSeconds", slashSettings.MinSeconds, slashesContext);
        JsonData::ReadPositive(slashes, "maxSeconds", slashSettings.MaxSeconds, slashesContext);
        JsonData::Read(slashes, "arcDegrees", slashSettings.ArcDegrees, slashesContext);
        // 軌跡の 0 番は本体の剣が使うので、分身は残りの本数まで。
        const int maxSlashCount = static_cast<int>(LucianSwordTrail::kMaxSegments) - 1;
        if (slashSettings.Count < 1 || slashSettings.Count > maxSlashCount)
        {
            JsonData::Fail(slashesContext + ".count", "must be 1 to " + std::to_string(maxSlashCount) + ".");
        }
        if (slashSettings.MaxRadius < slashSettings.MinRadius || slashSettings.MaxHeight < slashSettings.MinHeight ||
            slashSettings.MaxSeconds < slashSettings.MinSeconds)
        {
            JsonData::Fail(slashesContext, "maxRadius, maxHeight and maxSeconds must be at least their minimums.");
        }
        const Json& patterns = slashes.at("patterns");
        if (!patterns.is_array() || patterns.empty())
        {
            JsonData::Fail(slashesContext + ".patterns", "must be a nonempty array.");
        }
        for (std::size_t index = 0; index < patterns.size(); ++index)
        {
            const std::string patternContext = slashesContext + ".patterns[" + std::to_string(index) + "]";
            const Json& pattern = patterns[index];
            JsonData::CheckKeys(pattern, {"startRotationDegrees", "endRotationDegrees"}, true, patternContext);
            LucianSwordSlashDefinition definition;
            JsonData::Read(pattern, "startRotationDegrees", definition.StartRotationDegrees, patternContext);
            JsonData::Read(pattern, "endRotationDegrees", definition.EndRotationDegrees, patternContext);
            slashSettings.Patterns.push_back(definition);
        }
        return slashSettings;
    }

    void ReadAnimationDefinition(const Json& object, LucianAnimationDefinition& animationDefinition, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"animationFile", "mirrorAnimationFile", "loop", "footIKEnabled",
            "footIKMinContactRange", "modelYawOffsetDegrees"}, isAllRequired, context);
        JsonData::Read(object, "animationFile", animationDefinition.AnimationFile, context);
        JsonData::Read(object, "mirrorAnimationFile", animationDefinition.MirrorAnimationFile, context);
        JsonData::Read(object, "loop", animationDefinition.IsLooping, context);
        JsonData::Read(object, "footIKEnabled", animationDefinition.IsFootIKEnabled, context);
        JsonData::Read(object, "footIKMinContactRange", animationDefinition.FootIKMinContactRange, context);
        JsonData::Read(object, "modelYawOffsetDegrees", animationDefinition.ModelYawOffsetDegrees, context);
    }
}

namespace
{
    void ReadMovement(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const Json& movement = JsonData::Object(document, "movement", context);
        JsonData::CheckKeys(movement, {"gravity", "bodyPushWeight"}, true, context + ".movement");
        JsonData::Read(movement, "gravity", data.Movement.Gravity, context + ".movement");
        JsonData::Read(movement, "bodyPushWeight", data.Movement.BodyPushWeight, context + ".movement");
        if (data.Movement.BodyPushWeight < 0.0f)
        {
            JsonData::Fail(context + ".movement.bodyPushWeight", "must not be negative.");
        }
    }

    void ReadFootIK(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string footContext = context + ".footIK";
        const Json& foot = JsonData::Object(document, "footIK", context);
        JsonData::CheckKeys(foot, {"searchUp", "contactRange", "soleOffset", "positionWeight",
            "rotationWeight", "maxPelvisDrop", "pelvisDropRatePerSecond"}, true, footContext);
        JsonData::Read(foot, "searchUp", data.FootIK.SearchUp, footContext);
        JsonData::Read(foot, "contactRange", data.FootIK.ContactRange, footContext);
        JsonData::Read(foot, "soleOffset", data.FootIK.SoleOffset, footContext);
        JsonData::Read(foot, "positionWeight", data.FootIK.PositionWeight, footContext);
        JsonData::Read(foot, "rotationWeight", data.FootIK.RotationWeight, footContext);
        JsonData::Read(foot, "maxPelvisDrop", data.FootIK.MaxPelvisDrop, footContext);
        JsonData::Read(foot, "pelvisDropRatePerSecond", data.FootIK.PelvisDropRatePerSecond, footContext);
        // 範囲は FootIK::Settings の判定を共用する。
        const auto requireFoot = [&footContext](bool isValid, const char* key, const char* message)
        {
            if (!isValid)
            {
                JsonData::Fail(footContext + "." + key, message);
            }
        };
        const FootIK::Settings& footIK = data.FootIK;
        requireFoot(FootIK::Settings::IsValidDistance(footIK.SearchUp), "searchUp", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.ContactRange), "contactRange", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidOffset(footIK.SoleOffset), "soleOffset", "must be finite.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.PositionWeight), "positionWeight",
            "must be between 0 and 1.");
        requireFoot(FootIK::Settings::IsValidWeight(footIK.RotationWeight), "rotationWeight",
            "must be between 0 and 1.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.MaxPelvisDrop), "maxPelvisDrop", "must not be negative.");
        requireFoot(FootIK::Settings::IsValidDistance(footIK.PelvisDropRatePerSecond), "pelvisDropRatePerSecond",
            "must not be negative.");
        if (!footIK.IsValid())
        {
            JsonData::Fail(footContext, "contains values outside the allowed ranges.");
        }
    }

    void ReadSkirt(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string skirtContext = context + ".skirt";
        const Json& skirt = JsonData::Object(document, "skirt", context);
        JsonData::CheckKeys(skirt, {"thighRadius", "springThighRadius", "calfRadius", "legMargin", "springCalfRadius", "springLegMargin", "followStrength", "damping", "gravity",
            "edgeStiffness", "maxDisplacement", "maxSpeed", "resetDistance", "spring"}, true, skirtContext);
        JsonData::Read(skirt, "thighRadius", data.Skirt.ThighRadius, skirtContext);
        JsonData::Read(skirt, "springThighRadius", data.Skirt.SpringThighRadius, skirtContext);
        JsonData::Read(skirt, "calfRadius", data.Skirt.CalfRadius, skirtContext);
        JsonData::Read(skirt, "legMargin", data.Skirt.LegMargin, skirtContext);
        JsonData::Read(skirt, "springCalfRadius", data.Skirt.SpringCalfRadius, skirtContext);
        JsonData::Read(skirt, "springLegMargin", data.Skirt.SpringLegMargin, skirtContext);
        if (data.Skirt.ThighRadius <= 0.0f || data.Skirt.SpringThighRadius <= 0.0f || data.Skirt.CalfRadius <= 0.0f ||
            data.Skirt.SpringCalfRadius <= 0.0f || data.Skirt.LegMargin < 0.0f || data.Skirt.SpringLegMargin < 0.0f)
        {
            JsonData::Fail(skirtContext, "radii must be positive and the margin must not be negative.");
        }
        SkirtClothSettings& cloth = data.Skirt.Cloth;
        JsonData::Read(skirt, "followStrength", cloth.FollowStrength, skirtContext);
        JsonData::Read(skirt, "damping", cloth.Damping, skirtContext);
        JsonData::Read(skirt, "gravity", cloth.Gravity, skirtContext);
        JsonData::Read(skirt, "edgeStiffness", cloth.EdgeStiffness, skirtContext);
        JsonData::Read(skirt, "maxDisplacement", cloth.MaxDisplacement, skirtContext);
        JsonData::Read(skirt, "maxSpeed", cloth.MaxSpeed, skirtContext);
        JsonData::Read(skirt, "resetDistance", cloth.ResetDistance, skirtContext);
        data.Skirt.Spring = DecodeBoneSpring(JsonData::Object(skirt, "spring", skirtContext), skirtContext + ".spring");
    }

    // 空なら表示しない。名前があるときは一回だけ発射する効果に限る。
    void ReadBurstEffectName(const Json& object, const char* key, std::string& effectName, const std::string& context)
    {
        JsonData::Read(object, key, effectName, context);
        if (effectName.empty()) return;

        ParticleEffectData effect;
        std::string effectError;
        if (!ParticleEffectPresets::Load(effectName, effect, effectError))
        {
            JsonData::Fail(context + "." + key, effectError);
        }
        if (effect.IsLooping)
        {
            JsonData::Fail(context + "." + key, "must be a burst effect.");
        }
    }

    void ReadSword(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string swordContext = context + ".sword";
        const Json& sword = JsonData::Object(document, "sword", context);
        JsonData::CheckKeys(sword, {"gripPosition", "gripRotationDegrees", "backPosition", "backRotationDegrees",
            "backFollowSpeed", "hitEffect"}, true, swordContext);
        JsonData::Read(sword, "gripPosition", data.Sword.GripPosition, swordContext);
        JsonData::Read(sword, "gripRotationDegrees", data.Sword.GripRotationDegrees, swordContext);
        JsonData::Read(sword, "backPosition", data.Sword.BackPosition, swordContext);
        JsonData::Read(sword, "backRotationDegrees", data.Sword.BackRotationDegrees, swordContext);
        JsonData::Read(sword, "backFollowSpeed", data.Sword.BackFollowSpeed, swordContext);
        ReadBurstEffectName(sword, "hitEffect", data.Sword.HitEffect, swordContext);
    }

    void ReadDroneShooting(const Json& drone, LucianDroneShootingSettings& settings, const std::string& droneContext)
    {
        const std::string shootingContext = droneContext + ".shooting";
        const Json& shooting = JsonData::Object(drone, "shooting", droneContext);
        JsonData::CheckKeys(shooting, {"intervalSeconds", "projectileSpeed", "projectileLifetimeSeconds",
            "projectileRadius", "aimRayDistance", "aimPitchThresholdDegrees", "aimTransitionSeconds", "muzzleOffset", "projectileDiffuse", "projectileEmission", "attack", "cameraInteraction", "hitEffect", "muzzleEffect"},
            true, shootingContext);
        ReadBurstEffectName(shooting, "hitEffect", settings.HitEffect, shootingContext);
        ReadBurstEffectName(shooting, "muzzleEffect", settings.MuzzleEffect, shootingContext);
        const std::string cameraContext = shootingContext + ".cameraInteraction";
        Json cameraInteraction = JsonData::Object(shooting, "cameraInteraction", shootingContext);
        JsonData::CheckKeys(cameraInteraction, {"nearFadeEnabled", "farFadeEnabled", "nearFadeEnd", "nearFadeStart", "farFadeStart", "farFadeEnd"}, false, cameraContext);
        // 子弾はカメラを押さず、遮蔽判定にも使わない。
        cameraInteraction["collisionEnabled"] = false;
        cameraInteraction["occlusionFadeEnabled"] = false;
        CameraInteractionSettingsLoader::Read(cameraInteraction, settings.CameraInteraction, cameraContext);
        JsonData::Read(shooting, "intervalSeconds", settings.IntervalSeconds, shootingContext);
        JsonData::Read(shooting, "projectileSpeed", settings.ProjectileSpeed, shootingContext);
        JsonData::Read(shooting, "projectileLifetimeSeconds", settings.ProjectileLifetimeSeconds, shootingContext);
        JsonData::Read(shooting, "projectileRadius", settings.ProjectileRadius, shootingContext);
        JsonData::Read(shooting, "aimRayDistance", settings.AimRayDistance, shootingContext);
        JsonData::Read(shooting, "aimPitchThresholdDegrees", settings.AimPitchThresholdDegrees, shootingContext);
        JsonData::Read(shooting, "aimTransitionSeconds", settings.AimTransitionSeconds, shootingContext);
        JsonData::Read(shooting, "muzzleOffset", settings.MuzzleOffset, shootingContext);
        JsonData::Read(shooting, "projectileDiffuse", settings.ProjectileDiffuse, shootingContext);
        JsonData::Read(shooting, "projectileEmission", settings.ProjectileEmission, shootingContext);
        if (settings.IntervalSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".intervalSeconds", "must be positive.");
        }
        if (settings.ProjectileSpeed <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileSpeed", "must be positive.");
        }
        if (settings.ProjectileLifetimeSeconds <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileLifetimeSeconds", "must be positive.");
        }
        if (settings.ProjectileRadius <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".projectileRadius", "must be positive.");
        }
        if (settings.AimRayDistance <= 0.0f)
        {
            JsonData::Fail(shootingContext + ".aimRayDistance", "must be positive.");
        }
        if (!(settings.AimPitchThresholdDegrees > -90.0f && settings.AimPitchThresholdDegrees < 90.0f))
        {
            JsonData::Fail(shootingContext + ".aimPitchThresholdDegrees", "must be between -90 and 90.");
        }
        if (!(settings.AimTransitionSeconds > 0.0f))
        {
            JsonData::Fail(shootingContext + ".aimTransitionSeconds", "must be positive.");
        }
        if (JsonData::HasNegativeComponent(settings.ProjectileDiffuse))
        {
            JsonData::Fail(shootingContext + ".projectileDiffuse", "must not be negative.");
        }
        if (JsonData::HasNegativeComponent(settings.ProjectileEmission))
        {
            JsonData::Fail(shootingContext + ".projectileEmission", "must not be negative.");
        }
        AttackSettingsLoader::Read(JsonData::Object(shooting, "attack", shootingContext), settings.Attack, true, shootingContext + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Ranged)
        {
            JsonData::Fail(shootingContext + ".attack", "must be valid with type Ranged.");
        }
    }

    void ReadDrone(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string droneContext = context + ".drone";
        Json drone = JsonData::Object(document, "drone", context);
        // 旧データに追いつき距離がなければ、機能を無効のままにする。
        JsonData::ReadNonNegative(drone, "catchUpDistance", data.Drone.CatchUpDistance, droneContext);
        drone.erase("catchUpDistance");
        JsonData::CheckKeys(drone, {"offset", "followSpeed", "followLead", "fireOffset", "fireFollowSpeed", "rotationSpeed", "sideSwitchCooldownSeconds", "sideSwitchMargin", "hoverAmplitude", "hoverFrequency", "aimCameraFollowSpeed", "displayDiameter", "orbitDistance2D", "orbitHeight2D", "orbitAngularSpeed2D", "aimDeadZone2D",
            "grabSpeed", "grabDistance", "handOffset", "shooting"}, true, droneContext);
        JsonData::Read(drone, "offset", data.Drone.Offset, droneContext);
        JsonData::Read(drone, "followSpeed", data.Drone.FollowSpeed, droneContext);
        if (data.Drone.FollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".followSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "followLead", data.Drone.FollowLead, droneContext);
        if (!(data.Drone.FollowLead >= 0.0f && data.Drone.FollowLead <= 1.0f))
        {
            JsonData::Fail(droneContext + ".followLead", "must be between 0 and 1.");
        }
        JsonData::Read(drone, "fireOffset", data.Drone.FireOffset, droneContext);
        JsonData::Read(drone, "fireFollowSpeed", data.Drone.FireFollowSpeed, droneContext);
        if (data.Drone.FireFollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".fireFollowSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "rotationSpeed", data.Drone.RotationSpeed, droneContext);
        if (data.Drone.RotationSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".rotationSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "sideSwitchCooldownSeconds", data.Drone.SideSwitchCooldownSeconds, droneContext);
        if (data.Drone.SideSwitchCooldownSeconds < 0.0f)
        {
            JsonData::Fail(droneContext + ".sideSwitchCooldownSeconds", "must not be negative.");
        }
        JsonData::ReadNonNegative(drone, "sideSwitchMargin", data.Drone.SideSwitchMargin, droneContext);
        JsonData::Read(drone, "hoverAmplitude", data.Drone.HoverAmplitude, droneContext);
        if (data.Drone.HoverAmplitude < 0.0f)
        {
            JsonData::Fail(droneContext + ".hoverAmplitude", "must not be negative.");
        }
        JsonData::Read(drone, "hoverFrequency", data.Drone.HoverFrequency, droneContext);
        if (data.Drone.HoverFrequency < 0.0f)
        {
            JsonData::Fail(droneContext + ".hoverFrequency", "must not be negative.");
        }
        JsonData::Read(drone, "aimCameraFollowSpeed", data.Drone.AimCameraFollowSpeed, droneContext);
        if (data.Drone.AimCameraFollowSpeed < 0.0f)
        {
            JsonData::Fail(droneContext + ".aimCameraFollowSpeed", "must not be negative.");
        }
        JsonData::Read(drone, "displayDiameter", data.Drone.DisplayDiameter, droneContext);
        if (data.Drone.DisplayDiameter <= 0.0f)
        {
            JsonData::Fail(droneContext + ".displayDiameter", "must be positive.");
        }
        JsonData::Read(drone, "orbitDistance2D", data.Drone.OrbitDistance2D, droneContext);
        JsonData::Read(drone, "orbitHeight2D", data.Drone.OrbitHeight2D, droneContext);
        JsonData::Read(drone, "orbitAngularSpeed2D", data.Drone.OrbitAngularSpeed2D, droneContext);
        if (data.Drone.OrbitAngularSpeed2D <= 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitAngularSpeed2D", "must be positive.");
        }
        JsonData::ReadPositive(drone, "aimDeadZone2D", data.Drone.AimDeadZone2D, droneContext);
        if (data.Drone.AimDeadZone2D > 1.0f)
        {
            JsonData::Fail(droneContext + ".aimDeadZone2D", "must not exceed 1.");
        }
        JsonData::Read(drone, "grabSpeed", data.Drone.GrabSpeed, droneContext);
        JsonData::Read(drone, "grabDistance", data.Drone.GrabDistance, droneContext);
        JsonData::Read(drone, "handOffset", data.Drone.HandOffset, droneContext);
        if (data.Drone.GrabSpeed <= 0.0f)
        {
            JsonData::Fail(droneContext + ".grabSpeed", "must be positive.");
        }
        if (data.Drone.GrabDistance < 0.0f)
        {
            JsonData::Fail(droneContext + ".grabDistance", "must not be negative.");
        }
        if (data.Drone.OrbitDistance2D <= 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitDistance2D", "must be positive.");
        }
        if (data.Drone.OrbitHeight2D < 0.0f)
        {
            JsonData::Fail(droneContext + ".orbitHeight2D", "must not be negative.");
        }
        ReadDroneShooting(drone, data.Drone.Shooting, droneContext);
    }

    void ReadPodHoldSway(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string swayContext = context + ".podHoldSway";
        const Json& sway = JsonData::Object(document, "podHoldSway", context);
        JsonData::CheckKeys(sway, {"maxDegrees", "degreesPerSpeed", "ratePerSecond"}, true, swayContext);
        JsonData::ReadNonNegative(sway, "maxDegrees", data.PodHoldSway.MaxDegrees, swayContext);
        JsonData::ReadNonNegative(sway, "degreesPerSpeed", data.PodHoldSway.DegreesPerSpeed, swayContext);
        JsonData::ReadPositive(sway, "ratePerSecond", data.PodHoldSway.RatePerSecond, swayContext);
        if (data.PodHoldSway.MaxDegrees >= 90.0f)
        {
            JsonData::Fail(swayContext + ".maxDegrees", "must be less than 90.");
        }
    }

    void ReadJustEvade(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string justContext = context + ".justEvade";
        const Json& just = JsonData::Object(document, "justEvade", context);
        JsonData::CheckKeys(just, {"radiusScale", "messageSeconds", "slowTimeScale", "slowSeconds", "postInvincibilitySeconds", "ignoreEvadedAttack"}, false, justContext);
        for (const char* key : {"radiusScale", "messageSeconds", "slowTimeScale", "slowSeconds"})
        {
            if (!just.contains(key))
            {
                JsonData::Fail(justContext + "." + key, "is required.");
            }
        }
        JsonData::ReadNonNegative(just, "postInvincibilitySeconds", data.JustEvade.PostInvincibilitySeconds, justContext);
        JsonData::Read(just, "ignoreEvadedAttack", data.JustEvade.IsEvadedAttackIgnored, justContext);
        JsonData::Read(just, "radiusScale", data.JustEvade.RadiusScale, justContext);
        JsonData::Read(just, "messageSeconds", data.JustEvade.MessageSeconds, justContext);
        JsonData::Read(just, "slowTimeScale", data.JustEvade.SlowTimeScale, justContext);
        JsonData::Read(just, "slowSeconds", data.JustEvade.SlowSeconds, justContext);
        if (data.JustEvade.RadiusScale <= 0.0f)
        {
            JsonData::Fail(justContext + ".radiusScale", "must be positive.");
        }
        if (data.JustEvade.MessageSeconds < 0.0f)
        {
            JsonData::Fail(justContext + ".messageSeconds", "must not be negative.");
        }

        if (data.JustEvade.SlowTimeScale <= 0.0f || data.JustEvade.SlowTimeScale > 1.0f)
        {
            JsonData::Fail(justContext + ".slowTimeScale", "must be greater than 0 and at most 1.");
        }
        if (data.JustEvade.SlowSeconds < 0.0f)
        {
            JsonData::Fail(justContext + ".slowSeconds", "must not be negative.");
        }
    }

    void ReadAirHeavyShockwave(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string shockwaveContext = context + ".airHeavyShockwave";
        const Json& shockwave = JsonData::Object(document, "airHeavyShockwave", context);
        JsonData::CheckKeys(shockwave, {"forwardOffset", "radius", "height", "attack"}, true, shockwaveContext);
        JsonData::ReadNonNegative(shockwave, "forwardOffset", data.AirHeavyShockwave.ForwardOffset, shockwaveContext);
        JsonData::ReadPositive(shockwave, "radius", data.AirHeavyShockwave.Radius, shockwaveContext);
        JsonData::ReadPositive(shockwave, "height", data.AirHeavyShockwave.Height, shockwaveContext);
        AttackSettingsLoader::Read(JsonData::Object(shockwave, "attack", shockwaveContext), data.AirHeavyShockwave.Attack, true, shockwaveContext + ".attack");
        if (!data.AirHeavyShockwave.Attack.IsValid())
        {
            JsonData::Fail(shockwaveContext + ".attack", "contains values outside the allowed ranges.");
        }
    }

    void ReadAfterimage(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string afterimageContext = context + ".afterimage";
        const Json& afterimage = JsonData::Object(document, "afterimage", context);
        Json fields = afterimage;
        if (fields.contains("curve"))
        {
            const std::string curveContext = afterimageContext + ".curve";
            const Json& curve = JsonData::Object(afterimage, "curve", afterimageContext);
            JsonData::CheckKeys(curve, {"launchTime", "launchDistance", "brakeTime", "brakeDistance"}, true, curveContext);
            DirectX::SimpleMath::Vector2& launch = data.Afterimage.LaunchControl;
            DirectX::SimpleMath::Vector2& brake = data.Afterimage.BrakeControl;
            JsonData::Read(curve, "launchTime", launch.x, curveContext);
            JsonData::Read(curve, "launchDistance", launch.y, curveContext);
            JsonData::Read(curve, "brakeTime", brake.x, curveContext);
            JsonData::Read(curve, "brakeDistance", brake.y, curveContext);
            if (!(0.0f <= launch.x && launch.x <= brake.x && brake.x <= 1.0f))
            {
                JsonData::Fail(curveContext, "launchTime and brakeTime must be ordered within [0, 1].");
            }
            if (!(0.0f <= launch.y && launch.y <= brake.y && brake.y <= 1.0f))
            {
                JsonData::Fail(curveContext, "launchDistance and brakeDistance must be ordered within [0, 1].");
            }
            fields.erase("curve");
        }
        else
        {
            // 曲線を持たない旧データは従来の三次減速を再現する。
            data.Afterimage.LaunchControl = {1.0f / 3.0f, 1.0f};
            data.Afterimage.BrakeControl = {2.0f / 3.0f, 1.0f};
        }
        if (fields.contains("seconds"))
        {
            // 旧形式では全時間を飛行に使っていた。
            JsonData::CheckKeys(fields, {"distance", "seconds", "startAlpha", "bodyColor", "outlineColor", "outlineWidthScale"}, true, afterimageContext);
            JsonData::ReadPositive(fields, "seconds", data.Afterimage.FlightSeconds, afterimageContext);
        }
        else
        {
            JsonData::CheckKeys(fields, {"distance", "flightSeconds", "holdSeconds", "fadeSeconds", "startAlpha", "bodyColor", "outlineColor", "outlineWidthScale"}, true, afterimageContext);
            JsonData::ReadPositive(fields, "flightSeconds", data.Afterimage.FlightSeconds, afterimageContext);
            JsonData::ReadNonNegative(fields, "holdSeconds", data.Afterimage.HoldSeconds, afterimageContext);
            JsonData::ReadNonNegative(fields, "fadeSeconds", data.Afterimage.FadeSeconds, afterimageContext);
        }
        JsonData::ReadPositive(afterimage, "distance", data.Afterimage.Distance, afterimageContext);
        JsonData::ReadPositive(afterimage, "startAlpha", data.Afterimage.StartAlpha, afterimageContext);
        JsonData::Read(afterimage, "bodyColor", data.Afterimage.BodyColor, afterimageContext);
        JsonData::Read(afterimage, "outlineColor", data.Afterimage.OutlineColor, afterimageContext);
        JsonData::ReadPositive(afterimage, "outlineWidthScale", data.Afterimage.OutlineWidthScale, afterimageContext);
        if (data.Afterimage.BodyColor.x < 0.0f || data.Afterimage.BodyColor.y < 0.0f || data.Afterimage.BodyColor.z < 0.0f)
        {
            JsonData::Fail(afterimageContext + ".bodyColor", "must not be negative.");
        }
        if (data.Afterimage.StartAlpha > 1.0f)
        {
            JsonData::Fail(afterimageContext + ".startAlpha", "must be at most 1.");
        }
        if (data.Afterimage.OutlineColor.x < 0.0f || data.Afterimage.OutlineColor.y < 0.0f || data.Afterimage.OutlineColor.z < 0.0f)
        {
            JsonData::Fail(afterimageContext + ".outlineColor", "must not be negative.");
        }
    }

    void ReadLockFraming(const Json& lockOn, CameraLockFramingSettings& framing, const std::string& lockContext)
    {
        const std::string framingContext = lockContext + ".framing";
        const Json& framingObject = JsonData::Object(lockOn, "framing", lockContext);
        constexpr const char* kFramingKeys[] = {"lockLookSpeed", "unlockLookSpeed", "nearLookDistance", "farLookDistance",
            "armYawSpeed", "armPitchDegrees", "armPitchSpeed", "armPitchHeightScale", "minArmLength", "maxArmLength", "armDistanceScale",
            "armLengthSpeed", "armYawBoostStartDegrees", "armYawBoostRatePerSecond", "lockLookRecenterRatePerSecond"};
        JsonData::CheckKeys(framingObject, kFramingKeys, false, framingContext);
        for (const char* key : kFramingKeys)
        {
            // 旧設定では旋回と視線の補正項目を省略できる。
            const std::string_view name = key;
            if (name == "armYawBoostStartDegrees" || name == "armYawBoostRatePerSecond" || name == "lockLookRecenterRatePerSecond")
            {
                continue;
            }
            if (!framingObject.contains(key))
            {
                JsonData::Fail(framingContext + "." + key, "is required.");
            }
        }
        JsonData::ReadNonNegative(framingObject, "nearLookDistance", framing.NearLookDistance, framingContext);
        JsonData::Read(framingObject, "farLookDistance", framing.FarLookDistance, framingContext);
        if (framing.FarLookDistance <= framing.NearLookDistance)
        {
            JsonData::Fail(framingContext + ".farLookDistance", "must be greater than nearLookDistance.");
        }
        JsonData::ReadPositive(framingObject, "armYawSpeed", framing.ArmYawSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "armYawBoostStartDegrees", framing.ArmYawBoostStartDegrees, framingContext);
        if (framing.ArmYawBoostStartDegrees >= 180.0f)
        {
            JsonData::Fail(framingContext + ".armYawBoostStartDegrees", "must be less than 180.");
        }
        JsonData::ReadNonNegative(framingObject, "armYawBoostRatePerSecond", framing.ArmYawBoostRatePerSecond, framingContext);
        JsonData::Read(framingObject, "armPitchDegrees", framing.ArmPitchDegrees, framingContext);
        if (framing.ArmPitchDegrees <= -89.0f || framing.ArmPitchDegrees >= 89.0f)
        {
            JsonData::Fail(framingContext + ".armPitchDegrees", "must be greater than -89 and less than 89.");
        }
        JsonData::ReadPositive(framingObject, "armPitchSpeed", framing.ArmPitchSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "armPitchHeightScale", framing.ArmPitchHeightScale, framingContext);
        JsonData::ReadPositive(framingObject, "minArmLength", framing.MinArmLength, framingContext);
        JsonData::Read(framingObject, "maxArmLength", framing.MaxArmLength, framingContext);
        if (framing.MaxArmLength < framing.MinArmLength)
        {
            JsonData::Fail(framingContext + ".maxArmLength", "must be at least minArmLength.");
        }
        JsonData::ReadNonNegative(framingObject, "armDistanceScale", framing.ArmDistanceScale, framingContext);
        JsonData::ReadPositive(framingObject, "armLengthSpeed", framing.ArmLengthSpeed, framingContext);
        JsonData::ReadPositive(framingObject, "lockLookSpeed", framing.LockLookSpeed, framingContext);
        JsonData::ReadNonNegative(framingObject, "lockLookRecenterRatePerSecond", framing.LockLookRecenterRatePerSecond, framingContext);
        JsonData::ReadPositive(framingObject, "unlockLookSpeed", framing.UnlockLookSpeed, framingContext);
    }

    void ReadLockOn(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string lockContext = context + ".lockOn";
        const Json& lockOn = JsonData::Object(document, "lockOn", context);
        JsonData::CheckKeys(lockOn, {"acquireDistance", "releaseDistance", "switchStickDeadZone", "attackAssistDistance", "framing"}, true, lockContext);
        JsonData::Read(lockOn, "acquireDistance", data.LockOn.AcquireDistance, lockContext);
        JsonData::Read(lockOn, "releaseDistance", data.LockOn.ReleaseDistance, lockContext);
        if (data.LockOn.AcquireDistance <= 0.0f)
        {
            JsonData::Fail(lockContext + ".acquireDistance", "must be positive.");
        }
        if (data.LockOn.ReleaseDistance < data.LockOn.AcquireDistance)
        {
            JsonData::Fail(lockContext + ".releaseDistance", "must be at least acquireDistance.");
        }
        JsonData::Read(lockOn, "switchStickDeadZone", data.LockOn.SwitchStickDeadZone, lockContext);
        if (data.LockOn.SwitchStickDeadZone <= 0.0f || data.LockOn.SwitchStickDeadZone >= 1.0f)
        {
            JsonData::Fail(lockContext + ".switchStickDeadZone", "must be greater than 0 and less than 1.");
        }
        JsonData::ReadPositive(lockOn, "attackAssistDistance", data.LockOn.AttackAssistDistance, lockContext);
        ReadLockFraming(lockOn, data.LockFraming, lockContext);
    }

    void ReadDeath(const Json& document, LucianCharacterData& data, const std::string& context)
    {
        const std::string deathContext = context + ".death";
        const Json& death = JsonData::Object(document, "death", context);
        JsonData::CheckKeys(death, {"fadeStartRatio", "effect", "effectOffset", "emissionSeconds", "emissionInterval"}, true, deathContext);
        JsonData::ReadPositive(death, "emissionSeconds", data.Death.EmissionSeconds, deathContext);
        JsonData::ReadPositive(death, "emissionInterval", data.Death.EmissionInterval, deathContext);
        JsonData::ReadNonNegative(death, "fadeStartRatio", data.Death.FadeStartRatio, deathContext);
        if (data.Death.FadeStartRatio >= 1.0f)
        {
            JsonData::Fail(deathContext + ".fadeStartRatio", "must be less than 1.");
        }
        JsonData::Read(death, "effect", data.Death.Effect, deathContext);
        JsonData::Read(death, "effectOffset", data.Death.EffectOffset, deathContext);
        ParticleEffectData deathEffect;
        std::string deathError;
        if (!ParticleEffectPresets::Load(data.Death.Effect, deathEffect, deathError))
        {
            JsonData::Fail(deathContext + ".effect", deathError);
        }
        if (deathEffect.IsLooping) JsonData::Fail(deathContext + ".effect", "must be a burst effect.");
    }

    LucianCharacterData DecodeCharacter(Json document)
    {
        const std::string context = LucianDataLoader::kCharacterPath;
        int version = 0;
        JsonData::Read(document, "formatVersion", version, context);
        Json legacyCounter;
        // 旧形式の追加滞空時間は、読み込み時に反撃開始からの時刻に直す。
        if (version == kLegacyCharacterFormatVersion)
        {
            legacyCounter = JsonData::Object(document, "justEvadeAttack", context);
            document.erase("justEvadeAttack");
        }
        else
        {
            JsonData::RequireFormatVersion(document, kCharacterFormatVersion, context);
        }
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "footIK", "skirt", "sword", "drone",
            "podHoldSway", "earSpring", "actionDefaults", "phaseDefaults", "actions", "freeTransitions", "cameraShots", "lockOn", "justEvade", "airHeavyShockwave", "afterimage", "swordSlashes", "death"}, true, context);
        LucianCharacterData data;
        JsonData::Read(document, "maxHealth", data.MaxHealth, context);
        if (data.MaxHealth <= 0)
        {
            JsonData::Fail(context + ".maxHealth", "must be positive.");
        }

        ReadMovement(document, data, context);
        ReadFootIK(document, data, context);
        ReadSkirt(document, data, context);
        ReadSword(document, data, context);
        ReadDrone(document, data, context);
        ReadPodHoldSway(document, data, context);
        const std::string earContext = context + ".earSpring";
        data.EarSpring = DecodeBoneSpring(JsonData::Object(document, "earSpring", context), earContext);
        ReadJustEvade(document, data, context);
        ReadAirHeavyShockwave(document, data, context);
        ReadAfterimage(document, data, context);
        data.SwordSlashes = DecodeSwordSlashes(JsonData::Object(document, "swordSlashes", context), context + ".swordSlashes");
        ReadLockOn(document, data, context);
        ReadDeath(document, data, context);
        data.ActionSettings = ReadActionSettingsSet(document, legacyCounter, context);
        if (data.SwordSlashes.MaxSeconds > data.ActionSettings.JustEvadeAttackLift.InvisibleSeconds)
        {
            JsonData::Fail(context + ".swordSlashes.maxSeconds", "must not exceed actions.JustEvadeAttack.lift.invisibleSeconds.");
        }
        return data;
    }
}

bool LucianDataLoader::LoadCharacter(LucianCharacterData& outData, std::string& error)
{
    error.clear();
    try
    {
        outData = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

namespace
{
    LucianAnimationDefinitionSet DecodeAnimationDefinitions(const Json& document)
    {
        const std::string context = LucianDataLoader::kAnimationDefinitionPath;
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        LucianAnimationDefinition defaults;
        ReadAnimationDefinition(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animationsJson = JsonData::Object(document, "animations", context);
        const std::string animationsJsonContext = context + ".animations";
        JsonData::CheckKeys(animationsJson, LucianActionTable::kAnimationNames, true, animationsJsonContext);
        LucianAnimationDefinitionSet result;
        for (const LucianActionTable::AnimationEntry& row : kAnimations)
        {
            const char* name = row.Name;
            const LucianActionTable::AnimationMember member = row.Definition;
            LucianAnimationDefinition& animationDefinition = result.*member;
            animationDefinition = defaults;
            const std::string entryContext = animationsJsonContext + "." + name;
            ReadAnimationDefinition(JsonData::Object(animationsJson, name, animationsJsonContext), animationDefinition, false, entryContext);
            if (!animationDefinition.IsValid())
            {
                JsonData::Fail(entryContext, "contains values outside the allowed ranges.");
            }
        }
        return result;
    }
}

bool LucianDataLoader::LoadAnimationDefinitions(LucianAnimationDefinitionSet& outAnimationDefinitions, std::string& error)
{
    error.clear();
    try
    {
        outAnimationDefinitions = DecodeAnimationDefinitions(JsonData::LoadAsset(kAnimationDefinitionPath));
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

#if defined(_DEBUG)
namespace
{
    using OrderedJson = nlohmann::ordered_json;
    constexpr const char* kPhaseNames[] = {"Main", "Recovery", "Rise", "Hover", "Fall", "Landing", "Charge"};
    constexpr const char* kEndNames[] = {"Animation", "Time", "Grounded", "Input", "TimeAndHold", "Hold", "SlowMotion"};

    OrderedJson WriteAttack(const AttackSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["damage"] = value.Damage;
        result["knockbackSpeed"] = JsonData::Number(value.KnockbackSpeed);
        result["launchSpeed"] = JsonData::Number(value.LaunchSpeed);
        result["knockbackSeconds"] = JsonData::Number(value.KnockbackSeconds);
        result["shakeDistance"] = JsonData::Number(value.ShakeDistance);
        result["shakeSeconds"] = JsonData::Number(value.ShakeSeconds);
        result["type"] = (value.Type == AttackType::Melee) ? "Melee" : "Ranged";
        constexpr const char* strengths[] = {"None", "Light", "Medium", "Heavy"};
        result["strength"] = strengths[static_cast<int>(value.Strength)];
        return result;
    }

    OrderedJson WritePhase(const LucianActionPhaseSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["name"] = kPhaseNames[static_cast<int>(value.Phase)];
        result["animation"] = LucianActionTable::GetAnimationEntry(value.Animation).Name;
        result["end"] = kEndNames[static_cast<int>(value.End)];
        result["durationSeconds"] = JsonData::Number(value.DurationSeconds);
        result["allowLedgeFall"] = value.IsLedgeFallAllowed;
        result["forwardDistance"] = JsonData::Number(value.ForwardDistance);
        result["moveStartClipRatio"] = JsonData::Number(value.MoveStartClipRatio);
        result["moveEndClipRatio"] = JsonData::Number(value.MoveEndClipRatio);
        result["riseHeight"] = JsonData::Number(value.RiseHeight);
        result["fallSpeed"] = JsonData::Number(value.FallSpeed);
        result["spinTurns"] = JsonData::Number(value.SpinTurns);
        result["spinLeanDegrees"] = JsonData::Number(value.SpinLeanDegrees);
        OrderedJson playback = OrderedJson::object();
        playback["playbackSpeed"] = JsonData::Number(value.Playback.PlaybackSpeed);
        playback["startClipRatio"] = JsonData::Number(value.Playback.StartClipRatio);
        playback["holdClipRatio"] = JsonData::Number(value.Playback.StopClipRatio);
        result["playback"] = std::move(playback);
        return result;
    }

    OrderedJson WriteTransitions(const std::vector<LucianTransitionRule>& rules)
    {
        OrderedJson result = OrderedJson::array();
        for (const LucianTransitionRule& rule : rules)
        {
            OrderedJson entry = OrderedJson::object();
            for (const auto& [name, input] : kTransitionInputs)
            {
                if (input == rule.Input)
                {
                    entry["input"] = name;
                }
            }
            entry["target"] = LucianActionTable::GetActionStateEntry(rule.Target).Name;
            if (!rule.Window.IsWholeAction())
            {
                if (rule.Window.Phase)
                {
                    entry["phase"] = kPhaseNames[static_cast<int>(*rule.Window.Phase)];
                }
                entry[rule.Window.Phase ? "startPhaseRatio" : "startActionRatio"] = JsonData::Number(rule.Window.StartRatio);
                entry[rule.Window.Phase ? "endPhaseRatio" : "endActionRatio"] = JsonData::Number(rule.Window.EndRatio);
            }
            if (rule.Window.IsEndExclusive)
            {
                entry["isEndExclusive"] = true;
            }
            if (rule.IsGrounded)
            {
                entry["grounded"] = *rule.IsGrounded;
            }
            if (rule.HasDirection)
            {
                entry["hasDirection"] = *rule.HasDirection;
            }
            if (rule.BufferSeconds > 0.0f)
            {
                entry["bufferSeconds"] = JsonData::Number(rule.BufferSeconds);
            }
            if (rule.HoldSeconds > 0.0f)
            {
                entry["holdSeconds"] = JsonData::Number(rule.HoldSeconds);
            }
            result.push_back(std::move(entry));
        }
        return result;
    }

    OrderedJson WriteActionSettings(const LucianActionSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        result["attackHitboxRadius"] = JsonData::Number(value.AttackHitboxRadius);
        result["startSpeed"] = JsonData::Number(value.StartSpeed);
        result["maxSpeed"] = JsonData::Number(value.MaxSpeed);
        result["acceleration"] = JsonData::Number(value.Acceleration);
        result["deceleration"] = JsonData::Number(value.Deceleration);
        result["turnDegreesPerSecond"] = JsonData::Number(value.TurnDegreesPerSecond);
        result["minimumTurnSpeedScale"] = JsonData::Number(value.MinimumTurnSpeedScale);
        result["accelerationSeconds"] = JsonData::Number(value.AccelerationSeconds);
        result["decelerationSeconds"] = JsonData::Number(value.DecelerationSeconds);
        result["plantSeconds"] = JsonData::Number(value.PlantSeconds);
        result["minDurationSeconds"] = JsonData::Number(value.MinDurationSeconds);
        result["dashAttackDistance"] = JsonData::Number(value.DashAttackDistance);
        result["cooldownSeconds"] = JsonData::Number(value.CooldownSeconds);
        result["timeoutSeconds"] = JsonData::Number(value.TimeoutSeconds);
        result["directionMemorySeconds"] = JsonData::Number(value.DirectionMemorySeconds);
        result["rootMotionDelaySeconds"] = JsonData::Number(value.RootMotionDelaySeconds);
        result["directionDot"] = JsonData::Number(value.DirectionDot);
        result["turnSeconds"] = JsonData::Number(value.TurnSeconds);
        result["jumpVelocity"] = JsonData::Number(value.JumpVelocity);
        result["jumpGraceSeconds"] = JsonData::Number(value.JumpGraceSeconds);
        result["hopDecay"] = JsonData::Number(value.HopDecay);
        result["attack"] = WriteAttack(value.Attack);
        result["events"] = OrderedJson::array();
        for (const LucianActionEventDefinition& event : value.Events)
        {
            OrderedJson entry{{"name", event.Name}};
            if (event.Phase)
            {
                entry["phase"] = kPhaseNames[static_cast<int>(*event.Phase)];
            }
            constexpr const char* timeKeys[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            entry[timeKeys[static_cast<int>(event.TimeBasis)]] = JsonData::Number(event.Time);
            if (event.TimeBasis == LucianEventTime::ClipRatio)
            {
                entry["repeat"] = (event.Repeat == LucianEventRepeat::EachLoop) ? "eachLoop" : "once";
            }
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect)
            {
                entry["offset"] = {JsonData::Number(event.Offset.x), JsonData::Number(event.Offset.y), JsonData::Number(event.Offset.z)};
                // 既定値のときは書かず、既存のファイルの形を保つ。
                if (event.Attach != LucianEffectAttach::Character)
                {
                    entry["attach"] = "Sword";
                }
                if (event.LingerSeconds > 0.0f)
                {
                    entry["lingerSeconds"] = JsonData::Number(event.LingerSeconds);
                }
            }
            result["events"].push_back(std::move(entry));
        }
        result["transitions"] = WriteTransitions(value.Transitions);
        result["chargeLevels"] = OrderedJson::array();
        for (const LucianChargeLevelSettings& level : value.ChargeLevels)
        {
            result["chargeLevels"].push_back({{"minSeconds", JsonData::Number(level.MinSeconds)}, {"attack", WriteAttack(level.Attack)},
                {"rushSpeed", JsonData::Number(level.RushSpeed)}, {"rushMaxDistance", JsonData::Number(level.RushMaxDistance)},
                {"rushStopDistance", JsonData::Number(level.RushStopDistance)}, {"rushEffect", level.RushEffect}});
        }
        result["phases"] = OrderedJson::array();
        for (const LucianActionPhaseSettings& phase : value.Phases)
        {
            result["phases"].push_back(WritePhase(phase));
        }
        return result;
    }

    OrderedJson WriteAnimationDefinition(const LucianAnimationDefinition& value)
    {
        OrderedJson result = OrderedJson::object();
        result["animationFile"] = value.AnimationFile;
        result["mirrorAnimationFile"] = value.MirrorAnimationFile;
        result["loop"] = value.IsLooping;
        result["footIKEnabled"] = value.IsFootIKEnabled;
        result["footIKMinContactRange"] = JsonData::Number(value.FootIKMinContactRange);
        result["modelYawOffsetDegrees"] = JsonData::Number(value.ModelYawOffsetDegrees);
        return result;
    }

    // defaults はそのまま残し、各項目には差分だけを保存する。配列は順序と要素数を保つ。
    void RemoveDefaults(OrderedJson& entry, const OrderedJson& defaults)
    {
        for (OrderedJson::iterator it = entry.begin(); it != entry.end();)
        {
            if (!defaults.contains(it.key()))
            {
                ++it;
                continue;
            }
            const OrderedJson& defaultValue = defaults.at(it.key());
            if (it.value().is_object() && defaultValue.is_object())
            {
                RemoveDefaults(it.value(), defaultValue);
                if (it.value().empty())
                {
                    it = entry.erase(it);
                    continue;
                }
            }
            else if (it.value() == defaultValue)
            {
                it = entry.erase(it);
                continue;
            }
            ++it;
        }
    }

}

bool LucianDataLoader::SaveDroneProjectileCameraInteraction(const CameraInteractionSettings& settings, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        OrderedJson interaction = OrderedJson::object();
        CameraInteractionSettingsLoader::Write(interaction, settings);
        interaction.erase("collisionEnabled");
        interaction.erase("occlusionFadeEnabled");
        document["drone"]["shooting"]["cameraInteraction"] = std::move(interaction);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveAfterimagePlayback(const LucianAfterimageSettings& settings, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        OrderedJson& afterimage = document["afterimage"];
        afterimage.erase("seconds");
        afterimage["distance"] = JsonData::Number(settings.Distance);
        afterimage["flightSeconds"] = JsonData::Number(settings.FlightSeconds);
        afterimage["holdSeconds"] = JsonData::Number(settings.HoldSeconds);
        afterimage["fadeSeconds"] = JsonData::Number(settings.FadeSeconds);
        afterimage["curve"] = {
            {"launchTime", JsonData::Number(settings.LaunchControl.x)},
            {"launchDistance", JsonData::Number(settings.LaunchControl.y)},
            {"brakeTime", JsonData::Number(settings.BrakeControl.x)},
            {"brakeDistance", JsonData::Number(settings.BrakeControl.y)}
        };
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveBodySettings(const LucianSkirtSettings& skirt, const BoneSpringSettings& earSpring, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        const auto writeSpring = [](OrderedJson& object, const BoneSpringSettings& spring)
        {
            object["stiffness"] = JsonData::Number(spring.Stiffness);
            object["dampingRatePerSecond"] = JsonData::Number(spring.DampingRatePerSecond);
            object["inertia"] = JsonData::Number(spring.Inertia);
            object["maxDegrees"] = JsonData::Number(spring.MaxDegrees);
        };
        OrderedJson& object = document["skirt"];
        object["thighRadius"] = JsonData::Number(skirt.ThighRadius);
        object["springThighRadius"] = JsonData::Number(skirt.SpringThighRadius);
        object["calfRadius"] = JsonData::Number(skirt.CalfRadius);
        object["legMargin"] = JsonData::Number(skirt.LegMargin);
        object["springCalfRadius"] = JsonData::Number(skirt.SpringCalfRadius);
        object["springLegMargin"] = JsonData::Number(skirt.SpringLegMargin);
        object["followStrength"] = JsonData::Number(skirt.Cloth.FollowStrength);
        object["damping"] = JsonData::Number(skirt.Cloth.Damping);
        object["gravity"] = JsonData::Number(skirt.Cloth.Gravity);
        object["edgeStiffness"] = JsonData::Number(skirt.Cloth.EdgeStiffness);
        object["maxDisplacement"] = JsonData::Number(skirt.Cloth.MaxDisplacement);
        object["maxSpeed"] = JsonData::Number(skirt.Cloth.MaxSpeed);
        object["resetDistance"] = JsonData::Number(skirt.Cloth.ResetDistance);
        writeSpring(object["spring"], skirt.Spring);
        writeSpring(document["earSpring"], earSpring);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveCombatSettings(const LucianCharacterData& data, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        OrderedJson& foot = document["footIK"];
        foot["searchUp"] = JsonData::Number(data.FootIK.SearchUp);
        foot["contactRange"] = JsonData::Number(data.FootIK.ContactRange);
        foot["soleOffset"] = JsonData::Number(data.FootIK.SoleOffset);
        foot["positionWeight"] = JsonData::Number(data.FootIK.PositionWeight);
        foot["rotationWeight"] = JsonData::Number(data.FootIK.RotationWeight);
        foot["maxPelvisDrop"] = JsonData::Number(data.FootIK.MaxPelvisDrop);
        foot["pelvisDropRatePerSecond"] = JsonData::Number(data.FootIK.PelvisDropRatePerSecond);
        OrderedJson& just = document["justEvade"];
        just["radiusScale"] = JsonData::Number(data.JustEvade.RadiusScale);
        just["messageSeconds"] = JsonData::Number(data.JustEvade.MessageSeconds);
        just["slowTimeScale"] = JsonData::Number(data.JustEvade.SlowTimeScale);
        just["slowSeconds"] = JsonData::Number(data.JustEvade.SlowSeconds);
        just["ignoreEvadedAttack"] = data.JustEvade.IsEvadedAttackIgnored;
        just["postInvincibilitySeconds"] = JsonData::Number(data.JustEvade.PostInvincibilitySeconds);
        OrderedJson& lock = document["lockOn"];
        lock["acquireDistance"] = JsonData::Number(data.LockOn.AcquireDistance);
        lock["releaseDistance"] = JsonData::Number(data.LockOn.ReleaseDistance);
        lock["switchStickDeadZone"] = JsonData::Number(data.LockOn.SwitchStickDeadZone);
        lock["attackAssistDistance"] = JsonData::Number(data.LockOn.AttackAssistDistance);
        OrderedJson& framing = lock["framing"];
        framing["nearLookDistance"] = JsonData::Number(data.LockFraming.NearLookDistance);
        framing["farLookDistance"] = JsonData::Number(data.LockFraming.FarLookDistance);
        framing["armYawSpeed"] = JsonData::Number(data.LockFraming.ArmYawSpeed);
        framing["armYawBoostStartDegrees"] = JsonData::Number(data.LockFraming.ArmYawBoostStartDegrees);
        framing["armYawBoostRatePerSecond"] = JsonData::Number(data.LockFraming.ArmYawBoostRatePerSecond);
        framing["armPitchDegrees"] = JsonData::Number(data.LockFraming.ArmPitchDegrees);
        framing["armPitchSpeed"] = JsonData::Number(data.LockFraming.ArmPitchSpeed);
        framing["armPitchHeightScale"] = JsonData::Number(data.LockFraming.ArmPitchHeightScale);
        framing["minArmLength"] = JsonData::Number(data.LockFraming.MinArmLength);
        framing["maxArmLength"] = JsonData::Number(data.LockFraming.MaxArmLength);
        framing["armDistanceScale"] = JsonData::Number(data.LockFraming.ArmDistanceScale);
        framing["armLengthSpeed"] = JsonData::Number(data.LockFraming.ArmLengthSpeed);
        framing["lockLookSpeed"] = JsonData::Number(data.LockFraming.LockLookSpeed);
        framing["lockLookRecenterRatePerSecond"] = JsonData::Number(data.LockFraming.LockLookRecenterRatePerSecond);
        framing["unlockLookSpeed"] = JsonData::Number(data.LockFraming.UnlockLookSpeed);
        DecodeCharacter(document);
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveActionSettings(const LucianActionSettingsSet& actionSettingsSet, std::string& error)
{
    error.clear();
    try
    {
        if (!actionSettingsSet.IsValid())
        {
            JsonData::Fail("actions", "invalid action settings.");
        }
        const std::filesystem::path path = AssetPath::ResolveFilePath(kCharacterPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeCharacter(document);
        document["phaseDefaults"].erase("moveCancelTailSeconds");
        if (!document["phaseDefaults"].contains("spinLeanDegrees"))
        {
            document["phaseDefaults"]["spinLeanDegrees"] = JsonData::Number(LucianActionPhaseSettings{}.SpinLeanDegrees);
        }
        for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
        {
            const char* name = row.Name;
            const LucianActionTable::SettingsMember member = row.Settings;
            OrderedJson entry = WriteActionSettings(actionSettingsSet.*member);
            for (OrderedJson& phase : entry["phases"])
            {
                RemoveDefaults(phase, document["phaseDefaults"]);
            }
            RemoveDefaults(entry, document["actionDefaults"]);
            document["actions"][name] = std::move(entry);
        }
        const LucianJustEvadeAttackSettings& lift = actionSettingsSet.JustEvadeAttackLift;
        document["actions"]["JustEvadeAttack"]["lift"] = {
            {"radius", JsonData::Number(lift.Radius)},
            {"verticalRange", JsonData::Number(lift.VerticalRange)},
            {"riseHeight", JsonData::Number(lift.RiseHeight)},
            {"riseSeconds", JsonData::Number(lift.RiseSeconds)},
            {"invisibleSeconds", JsonData::Number(lift.InvisibleSeconds)},
            {"enemyFallSeconds", JsonData::Number(lift.EnemyFallSeconds)}};
        document["formatVersion"] = kCharacterFormatVersion;
        document.erase("justEvadeAttack");
        document["freeTransitions"] = WriteTransitions(actionSettingsSet.FreeTransitions);
        OrderedJson& shots = document["cameraShots"];
        shots = OrderedJson::object();
        for (const auto& [name, shot] : actionSettingsSet.CameraShots)
        {
            const CameraShotOffset& offset = shot.Offset;
            shots[name] = {
                {"positionOffset", {JsonData::Number(offset.Position.x), JsonData::Number(offset.Position.y), JsonData::Number(offset.Position.z)}},
                {"lookAtOffset", {JsonData::Number(offset.LookAt.x), JsonData::Number(offset.LookAt.y), JsonData::Number(offset.LookAt.z)}},
                {"armLengthOffset", JsonData::Number(offset.ArmLength)},
                {"fieldOfViewOffsetDegrees", JsonData::Number(offset.FieldOfViewDegrees)},
                {"yawOffsetDegrees", JsonData::Number(offset.YawDegrees)},
                {"pitchOffsetDegrees", JsonData::Number(offset.PitchDegrees)},
                {"blendInSeconds", JsonData::Number(shot.BlendInSeconds)},
                {"blendOutSeconds", JsonData::Number(shot.BlendOutSeconds)}};
            if (shot.IsHeldUntilActionEnd)
            {
                shots[name]["holdUntilActionEnd"] = true;
            }
            if (shot.IsHeldThroughRun)
            {
                shots[name]["holdThroughRun"] = true;
            }
            if (!shot.IsHeldUntilActionEnd && !shot.IsHeldThroughRun)
            {
                shots[name]["holdSeconds"] = JsonData::Number(shot.HoldSeconds);
            }
        }
        const LucianCharacterData decoded = DecodeCharacter(document);
        const LucianAnimationDefinitionSet animationDefinitions = DecodeAnimationDefinitions(JsonData::LoadAsset(kAnimationDefinitionPath));
        if (!decoded.ActionSettings.IsCompatible(animationDefinitions))
        {
            JsonData::Fail("actions", "incompatible with saved animations; save compatible animation settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}

bool LucianDataLoader::SaveAnimationDefinitions(const LucianAnimationDefinitionSet& animationDefinitions, std::string& error)
{
    error.clear();
    try
    {
        const std::filesystem::path path = AssetPath::ResolveFilePath(kAnimationDefinitionPath);
        OrderedJson document = JsonFile::LoadOrdered(path);
        DecodeAnimationDefinitions(document);
        for (const LucianActionTable::AnimationEntry& row : kAnimations)
        {
            const char* name = row.Name;
            const LucianActionTable::AnimationMember member = row.Definition;
            if (!(animationDefinitions.*member).IsValid())
            {
                JsonData::Fail(std::string("animations.") + name, "invalid animation settings.");
            }
            OrderedJson entry = WriteAnimationDefinition(animationDefinitions.*member);
            RemoveDefaults(entry, document["defaults"]);
            document["animations"][name] = std::move(entry);
        }
        const LucianAnimationDefinitionSet decoded = DecodeAnimationDefinitions(document);
        const LucianCharacterData character = DecodeCharacter(JsonData::LoadAsset(kCharacterPath));
        if (!character.ActionSettings.IsCompatible(decoded))
        {
            JsonData::Fail("animations", "incompatible with saved actions; save compatible action settings first.");
        }
        JsonFile::Save(path, document);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
#endif

bool LucianDataLoader::ValidateEventResources(const LucianActionSettingsSet& actionSettingsSet, std::string& error)
{
    error.clear();
    std::vector<SoundDefinition> sounds;
    if (!SoundDefinitionsLoader::Load(sounds, error)) return false;

    for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
    {
        const char* name = row.Name;
        const LucianActionTable::SettingsMember member = row.Settings;
        const LucianActionSettings& actionSettings = actionSettingsSet.*member;
        for (std::size_t index = 0; index < actionSettings.Events.size(); ++index)
        {
            const LucianActionEventDefinition& event = actionSettings.Events[index];
            const std::string context = std::string(name) + ".events[" + std::to_string(index) + "].name: ";
            const LucianActionEventKind kind = GetLucianActionEventKind(event.Name);
            if (kind == LucianActionEventKind::Sound)
            {
                const std::string soundName(GetLucianActionEventResourceName(event.Name));
                const std::vector<SoundDefinition>::iterator found = std::find_if(sounds.begin(), sounds.end(), [&soundName](const SoundDefinition& sound) { return sound.Name == soundName; });
                if (found == sounds.end())
                {
                    error = context + "unknown " + event.Name;
                    return false;
                }
                if (found->Settings.Category == SoundCategory::BGM || (found->Settings.IsLooping && event.Repeat == LucianEventRepeat::EachLoop))
                {
                    error = context + "action sounds must be SE; a looping sound uses repeat once.";
                    return false;
                }
            }
            else if (kind == LucianActionEventKind::Camera)
            {
                if (!actionSettingsSet.CameraShots.contains(GetLucianActionEventResourceName(event.Name)))
                {
                    error = context + "unknown " + event.Name + " (not in cameraShots)";
                    return false;
                }
            }
            else if (kind == LucianActionEventKind::Effect)
            {
                ParticleEffectData effect;
                if (!ParticleEffectPresets::Load(std::string(GetLucianActionEventResourceName(event.Name)), effect, error))
                {
                    error = context + error;
                    return false;
                }
                if (effect.IsLooping && event.Repeat == LucianEventRepeat::EachLoop)
                {
                    error = context + "a looping effect uses repeat once.";
                    return false;
                }
            }
        }
        // 詰め寄りの間だけ出し続けるため、循環するエフェクトに限る。
        for (std::size_t index = 0; index < actionSettings.ChargeLevels.size(); ++index)
        {
            const std::string& rushEffect = actionSettings.ChargeLevels[index].RushEffect;
            if (rushEffect.empty()) continue;

            const std::string context = std::string(name) + ".chargeLevels[" + std::to_string(index) + "].rushEffect: ";
            ParticleEffectData effect;
            if (!ParticleEffectPresets::Load(rushEffect, effect, error))
            {
                error = context + error;
                return false;
            }
            if (!effect.IsLooping)
            {
                error = context + "must be a looping effect (loop: true).";
                return false;
            }
        }
    }
    return true;
}
