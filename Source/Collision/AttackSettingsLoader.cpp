#include "Collision/AttackSettingsLoader.h"

#include "Collision/AttackSettings.h"

#include "File/JsonData.h"

using Json = nlohmann::json;

namespace AttackSettingsLoader
{
    void Read(const Json& object, AttackSettings& attack, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"damage", "type", "strength", "knockbackSpeed", "launchSpeed",
            "knockbackSeconds", "shakeDistance", "shakeSeconds", "hitStopSeconds"}, isAllRequired, context);
        JsonData::Read(object, "damage", attack.Damage, context);
        JsonData::ReadEnum(object, "type", attack.Type, {{"Melee", AttackType::Melee}, {"Ranged", AttackType::Ranged}},
            context);
        JsonData::ReadEnum(object, "strength", attack.Strength, {{"None", HitStrength::None},
            {"Light", HitStrength::Light}, {"Medium", HitStrength::Medium}, {"Heavy", HitStrength::Heavy}}, context);
        JsonData::Read(object, "knockbackSpeed", attack.KnockbackSpeed, context);
        JsonData::Read(object, "launchSpeed", attack.LaunchSpeed, context);
        JsonData::Read(object, "knockbackSeconds", attack.KnockbackSeconds, context);
        JsonData::Read(object, "shakeDistance", attack.ShakeDistance, context);
        JsonData::Read(object, "shakeSeconds", attack.ShakeSeconds, context);
        JsonData::Read(object, "hitStopSeconds", attack.HitStopSeconds, context);
    }

    void Write(nlohmann::ordered_json& object, const AttackSettings& attack)
    {
        constexpr const char* strengths[] = {"None", "Light", "Medium", "Heavy"};
        object["damage"] = attack.Damage;
        object["type"] = (attack.Type == AttackType::Melee) ? "Melee" : "Ranged";
        object["strength"] = strengths[static_cast<int>(attack.Strength)];
        object["knockbackSpeed"] = JsonData::Number(attack.KnockbackSpeed);
        object["launchSpeed"] = JsonData::Number(attack.LaunchSpeed);
        object["knockbackSeconds"] = JsonData::Number(attack.KnockbackSeconds);
        object["shakeDistance"] = JsonData::Number(attack.ShakeDistance);
        object["shakeSeconds"] = JsonData::Number(attack.ShakeSeconds);
        object["hitStopSeconds"] = JsonData::Number(attack.HitStopSeconds);
    }
}
