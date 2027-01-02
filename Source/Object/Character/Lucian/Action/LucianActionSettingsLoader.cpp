#include "Object/Character/Lucian/Action/LucianActionSettingsLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Collision/AttackSettingsLoader.h"
#include "File/JsonData.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"

// ===== 読み込み =====
namespace
{
    using Json = nlohmann::json;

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
            JsonData::CheckKeys(entry, {"name", "phase", "atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio", "repeat", "offset", "attach", "lingerSeconds", "dustEffect", "playback"}, false, entryContext);
            if (!entry.contains("name"))
            {
                JsonData::Fail(entryContext + ".name", "is required.");
            }
            LucianActionEventDefinition event;
            JsonData::Read(entry, "name", event.Name, entryContext);
            if (entry.contains("playback"))
            {
                if (GetLucianActionEventKind(event.Name) != LucianActionEventKind::Sound)
                {
                    JsonData::Fail(entryContext + ".playback", "is only valid for Sound events.");
                }
                JsonData::ReadEnum(entry, "playback", event.Playback, {{"OneShot", SoundPlayback::OneShot},
                    {"UntilPhaseEnd", SoundPlayback::UntilPhaseEnd}, {"UntilActionEnd", SoundPlayback::UntilActionEnd}}, entryContext);
            }
            if (entry.contains("dustEffect"))
            {
                if (GetLucianActionEventKind(event.Name) != LucianActionEventKind::Footstep)
                {
                    JsonData::Fail(entryContext + ".dustEffect", "is only valid for Footstep events.");
                }
                JsonData::Read(entry, "dustEffect", event.FootstepDust, entryContext);
            }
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
        {"heavyAttackHeld", LucianTransitionInput::HeavyAttackHeld},
        {"jumpPressed", LucianTransitionInput::JumpPressed},
        {"jumpHeld", LucianTransitionInput::JumpHeld},
        {"dashPressed", LucianTransitionInput::DashPressed},
        {"podProgramPressed", LucianTransitionInput::PodProgramPressed},
        {"guardHeld", LucianTransitionInput::GuardHeld},
        {"justEvadeSucceeded", LucianTransitionInput::JustEvadeSucceeded},
        {"justParrySucceeded", LucianTransitionInput::JustParrySucceeded},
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
        JsonData::CheckKeys(object, {"attackHitboxRadius", "attack", "swordTrail", "startSpeed", "maxSpeed",
            "acceleration", "deceleration", "turnDegreesPerSecond", "minimumTurnSpeedScale",
            "accelerationSeconds", "decelerationSeconds", "plantSeconds", "minDurationSeconds", "dashAttackDistance", "cooldownSeconds",
            "timeoutSeconds", "directionMemorySeconds", "rootMotionDelaySeconds",
            "directionDot", "turnSeconds",
            "jumpVelocity", "jumpGraceSeconds", "events", "transitions", "chargeLevels"}, isAllRequired, context);
        JsonData::Read(object, "attackHitboxRadius", actionSettings.AttackHitboxRadius, context);
        if (object.contains("attack"))
        {
            AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), actionSettings.Attack, isAllRequired, context + ".attack");
        }
        JsonData::Read(object, "swordTrail", actionSettings.SwordTrail, context);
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
        ReadActionEvents(object, actionSettings, context);
        ReadTransitions(object, "transitions", actionSettings.Transitions, context);
        ReadChargeLevels(object, actionSettings, context);
    }

    // モーフの名前がモデルにあるかは、モデルを読んだ後に LucianExpression が確かめる。
    void ReadExpressions(const Json& document, LucianActionSettingsSet& result, const std::string& context)
    {
        const Json& expressions = JsonData::Object(document, "expressions", context);
        for (const auto& [name, entry] : expressions.items())
        {
            const std::string expressionContext = context + ".expressions." + name;
            JsonData::CheckKeys(entry, {"weights", "blendInSeconds", "blendOutSeconds"}, true, expressionContext);
            LucianExpressionSettings expression;
            JsonData::ReadNonNegative(entry, "blendInSeconds", expression.BlendInSeconds, expressionContext);
            JsonData::ReadNonNegative(entry, "blendOutSeconds", expression.BlendOutSeconds, expressionContext);
            const Json& weights = JsonData::Object(entry, "weights", expressionContext);
            const std::string weightsContext = expressionContext + ".weights";
            for (const auto& [morph, value] : weights.items())
            {
                float weight = 0.0f;
                JsonData::ReadNonNegative(weights, morph.c_str(), weight, weightsContext);
                if (weight > LucianExpressionSettings::kMaxWeight)
                {
                    JsonData::Fail(weightsContext + "." + morph,
                        "must be at most " + std::to_string(static_cast<int>(LucianExpressionSettings::kMaxWeight)) + ".");
                }
                expression.Weights[morph] = weight;
            }
            result.Expressions[name] = std::move(expression);
        }
    }

    void ReadJustEvadeAttackLift(const Json& object, bool isLegacy, float durationSeconds,
        LucianJustEvadeAttackSettings& lift, const std::string& context)
    {
        const char* fallKey = isLegacy ? "enemyHoldSeconds" : "enemyFallSeconds";
        if (isLegacy)
        {
            // 旧形式は衝撃力を持たず、どの敵も浮かせていた。
            JsonData::CheckKeys(object, {"radius", "verticalRange", "riseHeight", "riseSeconds", "invisibleSeconds", fallKey}, true, context);
            lift.Strength = HitStrength::Heavy;
        }
        else
        {
            JsonData::CheckKeys(object, {"strength", "radius", "verticalRange", "riseHeight", "riseSeconds", "invisibleSeconds", fallKey}, true, context);
            AttackSettingsLoader::ReadStrength(object, "strength", lift.Strength, context);
        }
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
}

std::vector<LucianTransitionRule> LucianActionSettingsLoader::ReadFreeTransitions(const nlohmann::json& document, const std::string& context)
{
    std::vector<LucianTransitionRule> rules;
    ReadTransitions(document, "freeTransitions", rules, context);
    ValidateTransitions(rules, nullptr, context + ".freeTransitions");
    return rules;
}

LucianActionSettingsSet LucianActionSettingsLoader::Read(const Json& document, const Json& legacyCounter, bool isAirCounterRequired,
    const std::string& context)
{
    LucianActionSettings defaults;
    ReadActionSettings(JsonData::Object(document, "actionDefaults", context), defaults, true, context + ".actionDefaults");
    const Json& actionsJson = JsonData::Object(document, "actions", context);
    const std::string actionsJsonContext = context + ".actions";
    JsonData::CheckKeys(actionsJson, LucianActionTable::kActionSettingsNames, false, actionsJsonContext);
    LucianActionPhaseSettings phaseDefaults;
    ReadPhaseValues(JsonData::Object(document, "phaseDefaults", context), phaseDefaults, true, context + ".phaseDefaults");
    LucianActionSettingsSet result;
    for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
    {
        const char* name = row.Name;
        const LucianActionTable::SettingsMember member = row.Settings;
        if (member == &LucianActionSettingsSet::AirJustEvadeAttack && !isAirCounterRequired && !actionsJson.contains(name)) continue;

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
        if (member == &LucianActionSettingsSet::AirJustEvadeAttack)
        {
            const std::string pullContext = actionContext + ".pull";
            const Json& pull = JsonData::Object(entry, "pull", actionContext);
            JsonData::CheckKeys(pull, {"strength", "radius", "distance", "stopDistance", "seconds"}, true, pullContext);
            AttackSettingsLoader::ReadStrength(pull, "strength", result.AirCounterPull.Strength, pullContext);
            JsonData::ReadPositive(pull, "radius", result.AirCounterPull.Radius, pullContext);
            JsonData::ReadPositive(pull, "distance", result.AirCounterPull.Distance, pullContext);
            JsonData::ReadPositive(pull, "stopDistance", result.AirCounterPull.StopDistance, pullContext);
            JsonData::ReadPositive(pull, "seconds", result.AirCounterPull.Seconds, pullContext);
            if (result.AirCounterPull.StopDistance >= result.AirCounterPull.Radius)
            {
                JsonData::Fail(pullContext + ".stopDistance", "must be smaller than radius.");
            }
            if (result.AirCounterPull.Seconds >= actionSettings.Phases.front().DurationSeconds)
            {
                JsonData::Fail(pullContext + ".seconds", "must end before the counterattack ends.");
            }
            entry.erase("pull");
        }
        if (member == &LucianActionSettingsSet::JustEvadeWarp)
        {
            const std::string warpContext = actionContext + ".warp";
            const Json& warp = JsonData::Object(entry, "warp", actionContext);
            JsonData::CheckKeys(warp, {"maxDistance", "stopDistance"}, true, warpContext);
            JsonData::ReadPositive(warp, "maxDistance", result.JustEvadeWarpMove.MaxDistance, warpContext);
            JsonData::ReadPositive(warp, "stopDistance", result.JustEvadeWarpMove.StopDistance, warpContext);
            if (result.JustEvadeWarpMove.StopDistance >= result.JustEvadeWarpMove.MaxDistance)
            {
                JsonData::Fail(warpContext + ".stopDistance", "must be smaller than maxDistance.");
            }
            const LucianActionPhaseSettings& phase = actionSettings.Phases.front();
            if (phase.Animation != LucianAnimationState::JustEvade || phase.End != LucianPhaseEnd::Time || phase.DurationSeconds <= 0.0f)
            {
                JsonData::Fail(actionContext + ".phases[0]", "must play JustEvade and end with Time after a positive durationSeconds.");
            }
            entry.erase("warp");
        }
        if (member == &LucianActionSettingsSet::Guard)
        {
            const std::string guardContext = actionContext + ".guard";
            const Json& guard = JsonData::Object(entry, "guard", actionContext);
            LucianGuardSettings& guardHit = result.GuardHit;
            JsonData::CheckKeys(guard, {"damageRatio", "hitEffect", "parryEffect"}, true, guardContext);
            JsonData::ReadNonNegative(guard, "damageRatio", guardHit.DamageRatio, guardContext);
            JsonData::Read(guard, "hitEffect", guardHit.HitEffect, guardContext);
            JsonData::Read(guard, "parryEffect", guardHit.ParryEffect, guardContext);
            if (guardHit.DamageRatio > 1.0f) JsonData::Fail(guardContext + ".damageRatio", "must not exceed 1.");
            if (guardHit.HitEffect.empty()) JsonData::Fail(guardContext + ".hitEffect", "must not be empty.");
            if (guardHit.ParryEffect.empty()) JsonData::Fail(guardContext + ".parryEffect", "must not be empty.");
            const std::vector<LucianActionPhaseSettings>& phases = actionSettings.Phases;
            const bool isPosed = phases.size() == 2 && phases[0].Animation == LucianAnimationState::Guard && phases[1].Animation == LucianAnimationState::Guard;
            if (!isPosed || phases[0].End != LucianPhaseEnd::Animation || phases[1].End != LucianPhaseEnd::Input ||
                phases[0].Playback.StopClipRatio >= 1.0f || phases[1].Playback.StopClipRatio < phases[0].Playback.StopClipRatio)
            {
                JsonData::Fail(actionContext + ".phases", "requires Charge (Animation) and Main (Input) playing Guard, with the holdClipRatio of Charge below 1 and not after that of Main.");
            }
            entry.erase("guard");
        }
        if (member == &LucianActionSettingsSet::JustParry)
        {
            const std::string slowContext = actionContext + ".slowMotion";
            const Json& slow = JsonData::Object(entry, "slowMotion", actionContext);
            JsonData::CheckKeys(slow, {"timeScale", "seconds", "chainSeconds", "turnIntervalSeconds"}, true, slowContext);
            JsonData::ReadPositive(slow, "timeScale", result.JustParrySlowMotion.TimeScale, slowContext);
            JsonData::ReadPositive(slow, "seconds", result.JustParrySlowMotion.Seconds, slowContext);
            JsonData::ReadPositive(slow, "chainSeconds", result.JustParrySlowMotion.ChainSeconds, slowContext);
            JsonData::ReadPositive(slow, "turnIntervalSeconds", result.JustParrySlowMotion.TurnIntervalSeconds, slowContext);
            if (result.JustParrySlowMotion.TimeScale > 1.0f) JsonData::Fail(slowContext + ".timeScale", "must not exceed 1.");
            const LucianActionPhaseSettings& phase = actionSettings.Phases.front();
            if (phase.Animation != LucianAnimationState::Guard || phase.End != LucianPhaseEnd::SlowMotion || phase.DurationSeconds != 0.0f)
            {
                JsonData::Fail(actionContext + ".phases[0]", "must play Guard and end with SlowMotion without durationSeconds.");
            }
            entry.erase("slowMotion");
        }
        if (member == &LucianActionSettingsSet::ParryCounter)
        {
            const std::string dashContext = actionContext + ".dash";
            const Json& dash = JsonData::Object(entry, "dash", actionContext);
            JsonData::CheckKeys(dash, {"stopDistance"}, true, dashContext);
            JsonData::ReadPositive(dash, "stopDistance", result.ParryCounterDash.StopDistance, dashContext);
            const std::vector<LucianActionPhaseSettings>& phases = actionSettings.Phases;
            if (phases.size() != 2 || phases[0].End != LucianPhaseEnd::Time || phases[0].DurationSeconds <= 0.0f ||
                phases[1].End != LucianPhaseEnd::Animation || phases[0].Animation != phases[1].Animation ||
                phases[1].Playback.StartClipRatio != phases[0].Playback.StopClipRatio)
            {
                JsonData::Fail(actionContext + ".phases", "requires Charge (Time) and Main (Animation) with the same animation, and Main must start at the holdClipRatio of Charge.");
            }
            entry.erase("dash");
        }
        if (member == &LucianActionSettingsSet::DroneBeam)
        {
            const std::string beamContext = actionContext + ".beam";
            const Json& beam = JsonData::Object(entry, "beam", actionContext);
            LucianDroneBeamSettings& shot = result.DroneBeamShot;
            JsonData::CheckKeys(beam, {"length", "seconds", "handOffset", "coreRadius", "glowRadius", "afterglowSeconds", "markLength", "markSeconds",
                "gatherDistance", "orbRadius", "coreColor", "glowColor", "hitEffect"}, true, beamContext);
            JsonData::ReadPositive(beam, "length", shot.Length, beamContext);
            JsonData::ReadPositive(beam, "seconds", shot.Seconds, beamContext);
            JsonData::Read(beam, "handOffset", shot.HandOffset, beamContext);
            JsonData::ReadPositive(beam, "coreRadius", shot.CoreRadius, beamContext);
            JsonData::ReadPositive(beam, "glowRadius", shot.GlowRadius, beamContext);
            JsonData::ReadPositive(beam, "afterglowSeconds", shot.AfterglowSeconds, beamContext);
            JsonData::ReadPositive(beam, "markLength", shot.MarkLength, beamContext);
            JsonData::ReadPositive(beam, "markSeconds", shot.MarkSeconds, beamContext);
            JsonData::ReadPositive(beam, "gatherDistance", shot.GatherDistance, beamContext);
            JsonData::ReadPositive(beam, "orbRadius", shot.OrbRadius, beamContext);
            JsonData::Read(beam, "coreColor", shot.CoreColor, beamContext);
            JsonData::Read(beam, "glowColor", shot.GlowColor, beamContext);
            JsonData::Read(beam, "hitEffect", shot.HitEffect, beamContext);
            if (shot.HitEffect.empty())
            {
                JsonData::Fail(beamContext + ".hitEffect", "must not be empty.");
            }
            entry.erase("beam");
        }
        if (member == &LucianActionSettingsSet::AirDroneBeam)
        {
            // 地上版と共用する値を書いても使われないため、書かれていたら知らせる。
            for (const char* key : {"attack", "attackHitboxRadius", "turnDegreesPerSecond", "cooldownSeconds"})
            {
                if (entry.contains(key))
                {
                    JsonData::Fail(actionContext + "." + key, "is shared with DroneBeam; set it there.");
                }
            }
        }
        if (member == &LucianActionSettingsSet::LaunchAttack)
        {
            const std::string launchContext = actionContext + ".launch";
            const Json& launch = JsonData::Object(entry, "launch", actionContext);
            JsonData::CheckKeys(launch, {"riseHeight", "riseSeconds", "enemyHoldSeconds"}, true, launchContext);
            JsonData::ReadPositive(launch, "riseHeight", result.Launch.RiseHeight, launchContext);
            JsonData::ReadPositive(launch, "riseSeconds", result.Launch.RiseSeconds, launchContext);
            JsonData::ReadNonNegative(launch, "enemyHoldSeconds", result.Launch.EnemyHoldSeconds, launchContext);
            entry.erase("launch");
        }
        if (member == &LucianActionSettingsSet::LaunchRiseAttack)
        {
            // 同じ一撃の続きなので、攻撃の値と軌跡は切り上げの方だけに書く。
            for (const char* key : {"attack", "attackHitboxRadius", "swordTrail"})
            {
                if (entry.contains(key))
                {
                    JsonData::Fail(actionContext + "." + key, "is shared with LaunchAttack; set it there.");
                }
            }
            // 浮かせる設定は、表で先にある LaunchAttack から読み終えている。
            if (actionSettings.Phases.front().DurationSeconds < result.Launch.RiseSeconds)
            {
                JsonData::Fail(actionContext + ".phases[0].durationSeconds", "must not be shorter than LaunchAttack.launch.riseSeconds.");
            }
        }
        if (member == &LucianActionSettingsSet::DroneBeam || member == &LucianActionSettingsSet::AirDroneBeam)
        {
            // 光線の設定は、表で先にある DroneBeam から読み終えている。
            const LucianDroneBeamSettings& shot = result.DroneBeamShot;
            if (actionSettings.Phases.size() != 3 || shot.Seconds > actionSettings.Phases[1].DurationSeconds)
            {
                JsonData::Fail(actionContext + ".phases", "requires Charge, Main and Recovery, and Main must not be shorter than DroneBeam.beam.seconds.");
            }
            if (shot.MarkSeconds >= actionSettings.Phases[0].DurationSeconds)
            {
                JsonData::Fail(actionContext + ".phases", "Charge must be longer than DroneBeam.beam.markSeconds.");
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
        if (member == &LucianActionSettingsSet::AirJustEvadeAttack)
        {
            for (std::size_t i = 0; i < actionSettings.Events.size(); ++i)
            {
                const LucianActionEventDefinition& event = actionSettings.Events[i];
                if (GetLucianActionEventKind(event.Name) != LucianActionEventKind::HitboxOn) continue;
                if (event.TimeBasis != LucianEventTime::PhaseSeconds || event.Time < result.AirCounterPull.Seconds ||
                    event.Time >= actionSettings.Phases.front().DurationSeconds)
                {
                    JsonData::Fail(actionContext + ".events[" + std::to_string(i) + "].atPhaseSeconds",
                        "the hitbox must open after the pull and before the counterattack ends.");
                }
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
    result.FreeTransitions = ReadFreeTransitions(document, context);
    ReadExpressions(document, result, context);
    if (!result.IsValid())
    {
        JsonData::Fail(actionsJsonContext, "contains values outside the allowed ranges; transitions are only allowed on actions that decide their own end.");
    }
    return result;
}

// ===== 書き込み（Debug のみ） =====
#if defined(_DEBUG)
namespace
{
    using OrderedJson = nlohmann::ordered_json;
    constexpr const char* kPhaseNames[] = {"Main", "Recovery", "Rise", "Hover", "Fall", "Landing", "Charge"};
    constexpr const char* kEndNames[] = {"Animation", "Time", "Grounded", "Input", "TimeAndHold", "Hold", "SlowMotion"};

    OrderedJson WriteAttack(const AttackSettings& value)
    {
        OrderedJson result = OrderedJson::object();
        AttackSettingsLoader::Write(result, value);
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
        result["attack"] = WriteAttack(value.Attack);
        result["swordTrail"] = value.SwordTrail;
        result["events"] = OrderedJson::array();
        for (const LucianActionEventDefinition& event : value.Events)
        {
            OrderedJson entry{{"name", event.Name}};
            if (event.Playback == SoundPlayback::OneShot) entry["playback"] = "OneShot";
            if (event.Playback == SoundPlayback::UntilPhaseEnd) entry["playback"] = "UntilPhaseEnd";
            if (event.Playback == SoundPlayback::UntilActionEnd) entry["playback"] = "UntilActionEnd";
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
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Footstep && !event.FootstepDust.empty())
            {
                entry["dustEffect"] = event.FootstepDust;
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
}

void LucianActionSettingsLoader::Write(nlohmann::ordered_json& document, const LucianActionSettingsSet& actionSettingsSet)
{
    document["phaseDefaults"].erase("moveCancelTailSeconds");
    if (!document["phaseDefaults"].contains("spinLeanDegrees"))
    {
        document["phaseDefaults"]["spinLeanDegrees"] = JsonData::Number(LucianActionPhaseSettings{}.SpinLeanDegrees);
    }
    for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
    {
        const char* name = row.Name;
        const LucianActionTable::SettingsMember member = row.Settings;
        if (member == &LucianActionSettingsSet::AirJustEvadeAttack && actionSettingsSet.AirJustEvadeAttack.Phases.empty()) continue;

        OrderedJson entry = WriteActionSettings(actionSettingsSet.*member);
        for (OrderedJson& phase : entry["phases"])
        {
            JsonData::RemoveDefaults(phase, document["phaseDefaults"]);
        }
        JsonData::RemoveDefaults(entry, document["actionDefaults"]);
        document["actions"][name] = std::move(entry);
    }
    const LucianJustEvadeAttackSettings& lift = actionSettingsSet.JustEvadeAttackLift;
    document["actions"]["JustEvadeAttack"]["lift"] = {
        {"strength", AttackSettingsLoader::GetStrengthName(lift.Strength)},
        {"radius", JsonData::Number(lift.Radius)},
        {"verticalRange", JsonData::Number(lift.VerticalRange)},
        {"riseHeight", JsonData::Number(lift.RiseHeight)},
        {"riseSeconds", JsonData::Number(lift.RiseSeconds)},
        {"invisibleSeconds", JsonData::Number(lift.InvisibleSeconds)},
        {"enemyFallSeconds", JsonData::Number(lift.EnemyFallSeconds)}};
    if (!actionSettingsSet.AirJustEvadeAttack.Phases.empty())
    {
        const LucianAirCounterPullSettings& pull = actionSettingsSet.AirCounterPull;
        document["actions"]["AirJustEvadeAttack"]["pull"] = {
            {"strength", AttackSettingsLoader::GetStrengthName(pull.Strength)},
            {"radius", JsonData::Number(pull.Radius)}, {"distance", JsonData::Number(pull.Distance)},
            {"stopDistance", JsonData::Number(pull.StopDistance)}, {"seconds", JsonData::Number(pull.Seconds)}};
    }
    document["actions"]["JustEvadeWarp"]["warp"] = {
        {"maxDistance", JsonData::Number(actionSettingsSet.JustEvadeWarpMove.MaxDistance)},
        {"stopDistance", JsonData::Number(actionSettingsSet.JustEvadeWarpMove.StopDistance)}};
    document["actions"]["Guard"]["guard"] = {
        {"damageRatio", JsonData::Number(actionSettingsSet.GuardHit.DamageRatio)},
        {"hitEffect", actionSettingsSet.GuardHit.HitEffect},
        {"parryEffect", actionSettingsSet.GuardHit.ParryEffect}};
    document["actions"]["JustParry"]["slowMotion"] = {
        {"timeScale", JsonData::Number(actionSettingsSet.JustParrySlowMotion.TimeScale)},
        {"seconds", JsonData::Number(actionSettingsSet.JustParrySlowMotion.Seconds)},
        {"chainSeconds", JsonData::Number(actionSettingsSet.JustParrySlowMotion.ChainSeconds)},
        {"turnIntervalSeconds", JsonData::Number(actionSettingsSet.JustParrySlowMotion.TurnIntervalSeconds)}};
    // 値が一つだけの一覧は配列と区別が付かないため、項目へ直接書く。
    document["actions"]["ParryCounter"]["dash"]["stopDistance"] = JsonData::Number(actionSettingsSet.ParryCounterDash.StopDistance);
    document["actions"]["LaunchAttack"]["launch"] = {
        {"riseHeight", JsonData::Number(actionSettingsSet.Launch.RiseHeight)},
        {"riseSeconds", JsonData::Number(actionSettingsSet.Launch.RiseSeconds)},
        {"enemyHoldSeconds", JsonData::Number(actionSettingsSet.Launch.EnemyHoldSeconds)}};
    const LucianDroneBeamSettings& beam = actionSettingsSet.DroneBeamShot;
    document["actions"]["DroneBeam"]["beam"] = {
        {"length", JsonData::Number(beam.Length)},
        {"seconds", JsonData::Number(beam.Seconds)},
        {"handOffset", {JsonData::Number(beam.HandOffset.x), JsonData::Number(beam.HandOffset.y), JsonData::Number(beam.HandOffset.z)}},
        {"coreRadius", JsonData::Number(beam.CoreRadius)},
        {"glowRadius", JsonData::Number(beam.GlowRadius)},
        {"afterglowSeconds", JsonData::Number(beam.AfterglowSeconds)},
        {"markLength", JsonData::Number(beam.MarkLength)},
        {"markSeconds", JsonData::Number(beam.MarkSeconds)},
        {"gatherDistance", JsonData::Number(beam.GatherDistance)},
        {"orbRadius", JsonData::Number(beam.OrbRadius)},
        {"coreColor", {JsonData::Number(beam.CoreColor.x), JsonData::Number(beam.CoreColor.y), JsonData::Number(beam.CoreColor.z)}},
        {"glowColor", {JsonData::Number(beam.GlowColor.x), JsonData::Number(beam.GlowColor.y), JsonData::Number(beam.GlowColor.z)}},
        {"hitEffect", beam.HitEffect}};
    document["freeTransitions"] = WriteTransitions(actionSettingsSet.FreeTransitions);
    OrderedJson& expressions = document["expressions"];
    expressions = OrderedJson::object();
    for (const auto& [name, expression] : actionSettingsSet.Expressions)
    {
        OrderedJson weights = OrderedJson::object();
        for (const auto& [morph, weight] : expression.Weights)
        {
            weights[morph] = JsonData::Number(weight);
        }
        expressions[name] = {
            {"weights", std::move(weights)},
            {"blendInSeconds", JsonData::Number(expression.BlendInSeconds)},
            {"blendOutSeconds", JsonData::Number(expression.BlendOutSeconds)}};
    }
}
#endif
