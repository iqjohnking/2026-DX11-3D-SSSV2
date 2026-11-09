#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

#include <array>
#include <stdexcept>
#include <utility>

#include "Collision/AttackSettingsLoader.h"

#include "File/JsonData.h"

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
    constexpr std::array<std::pair<const char*, AnimationMember>, 7> kAnimations =
    {{
        {"Idle", &EnemyRobotAnimationDefinitionSet::Idle},
        {"Walk", &EnemyRobotAnimationDefinitionSet::Walk},
        {"WalkBack", &EnemyRobotAnimationDefinitionSet::WalkBack},
        {"Run", &EnemyRobotAnimationDefinitionSet::Run},
        {"Shoot", &EnemyRobotAnimationDefinitionSet::Shoot},
        {"Damage", &EnemyRobotAnimationDefinitionSet::Damage},
        {"Death", &EnemyRobotAnimationDefinitionSet::Death},
    }};

    void ReadAction(const Json& object, EnemyRobotActionSettings& action, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"detectionRange", "stopDistance", "maxSpeed", "turnSpeed"}, isAllRequired, context);
        JsonData::Read(object, "detectionRange", action.DetectionRange, context);
        JsonData::Read(object, "stopDistance", action.StopDistance, context);
        JsonData::Read(object, "maxSpeed", action.MaxSpeed, context);
        JsonData::Read(object, "turnSpeed", action.TurnSpeed, context);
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
            JsonData::CheckKeys(entry, {"atClipRatio", "name", "repeat"}, true, entryPath);
            AnimationEventMarker marker;
            JsonData::Read(entry, "atClipRatio", marker.ClipRatio, entryPath);
            JsonData::Read(entry, "name", marker.Name, entryPath);
            JsonData::ReadEnum(entry, "repeat", marker.Repeat, {{"once", AnimationEventRepeat::Once}, {"eachLoop", AnimationEventRepeat::EachLoop}}, entryPath);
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
            const bool isValidName = (context.ends_with(".Shoot") && (event.Name == "Shoot" || event.Name == "ShootEnd")) ||
                (context.ends_with(".Damage") && event.Name == "DamageEnd") || (context.ends_with(".Death") && event.Name == "DeathRemove");
            if (!isValidName)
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

        const Json& movement = JsonData::Object(document, "movement", context);
        JsonData::CheckKeys(movement, {"gravity", "bodyPushWeight"}, true, context + ".movement");
        JsonData::Read(movement, "gravity", data.Movement.Gravity, context + ".movement");
        JsonData::Read(movement, "bodyPushWeight", data.Movement.BodyPushWeight, context + ".movement");
        if (data.Movement.BodyPushWeight < 0.0f)
        {
            JsonData::Fail(context + ".movement.bodyPushWeight", "must not be negative.");
        }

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
        JsonData::CheckKeys(object, {"triggerRange", "radius", "chargeSeconds", "activeSeconds", "recoverySeconds", "warningColor", "attack"},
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
        AttackSettingsLoader::Read(JsonData::Object(object, "attack", context), settings.Attack, true, context + ".attack");
        if (!settings.Attack.IsValid() || settings.Attack.Type != AttackType::Melee)
        {
            JsonData::Fail(context + ".attack", "must be valid with type Melee.");
        }
        return settings;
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

bool EnemyRobotDataLoader::LoadCharacter(const char* path, EnemyRobotData& outData, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = path;
        const Json document = JsonData::LoadAsset(path);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document, {"formatVersion", "maxHealth", "movement", "body", "actionDefaults", "actions", "electricAttack"},
            true, context);
        EnemyRobotData data = ReadCharacter(document, context);
        const std::string attackContext = context + ".electricAttack";
        data.ElectricAttack = ReadElectricAttack(JsonData::Object(document, "electricAttack", context), attackContext);
        // 歩行の停止位置で放電を始められるようにする。
        if (data.ElectricAttack.TriggerRange <= data.Actions.Walk.StopDistance)
        {
            JsonData::Fail(attackContext + ".triggerRange", "must be greater than actions.Walk.stopDistance.");
        }
        outData = std::move(data);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool EnemyRobotDataLoader::LoadRangedCharacter(
    EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kRangedCharacterPath;
        const Json document = JsonData::LoadAsset(kRangedCharacterPath);
        JsonData::RequireFormatVersion(document, kFormatVersion, context);
        JsonData::CheckKeys(document,
            {"formatVersion", "maxHealth", "movement", "body", "actionDefaults", "actions", "shooting"}, true, context);
        EnemyRobotData data = ReadCharacter(document, context);
        EnemyRobotShootingSettings shooting = ReadShooting(JsonData::Object(document, "shooting", context),
            context + ".shooting");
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

bool EnemyRobotDataLoader::LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error)
{
    error.clear();
    try
    {
        const std::string context = kAnimationPath;
        const Json document = JsonData::LoadAsset(kAnimationPath);
        JsonData::RequireFormatVersion(document, 2, context);
        JsonData::CheckKeys(document, {"formatVersion", "defaults", "animations"}, true, context);
        EnemyRobotAnimationDefinition defaults;
        ReadAnimation(JsonData::Object(document, "defaults", context), defaults, true, context + ".defaults");
        const Json& animations = JsonData::Object(document, "animations", context);
        const std::string animationsContext = context + ".animations";
        JsonData::CheckKeys(animations, {"Idle", "Walk", "WalkBack", "Run", "Shoot", "Damage", "Death"}, true,
            animationsContext);
        EnemyRobotAnimationDefinitionSet result;
        for (const auto& [name, member] : kAnimations)
        {
            EnemyRobotAnimationDefinition& animation = result.*member;
            animation = defaults;
            ReadAnimation(JsonData::Object(animations, name, animationsContext), animation, false,
                animationsContext + "." + name);
        }
        outAnimations = std::move(result);
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
