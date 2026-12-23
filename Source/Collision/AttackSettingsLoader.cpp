#include "Collision/AttackSettingsLoader.h"

#include "Collision/AttackSettings.h"

#include "File/JsonData.h"

using Json = nlohmann::json;

namespace AttackSettingsLoader
{
    void Read(const Json& object, AttackSettings& attack, bool isAllRequired, const std::string& context)
    {
        JsonData::CheckKeys(object, {"damage", "type", "strength", "knockbackSpeed", "launchSpeed",
            "airPopUpHeight", "airPopUpSeconds", "airSlamSpeed", "knockbackSeconds", "shakeDistance", "shakeSeconds", "hitStopSeconds"}, isAllRequired, context);
        JsonData::Read(object, "damage", attack.Damage, context);
        JsonData::ReadEnum(object, "type", attack.Type, {{"Melee", AttackType::Melee}, {"Ranged", AttackType::Ranged}},
            context);
        ReadStrength(object, "strength", attack.Strength, context);
        JsonData::Read(object, "knockbackSpeed", attack.KnockbackSpeed, context);
        JsonData::Read(object, "launchSpeed", attack.LaunchSpeed, context);
        JsonData::ReadNonNegative(object, "airPopUpHeight", attack.AirPopUpHeight, context);
        JsonData::ReadNonNegative(object, "airPopUpSeconds", attack.AirPopUpSeconds, context);
        if (attack.AirPopUpHeight > 0.0f && attack.AirPopUpSeconds <= 0.0f)
        {
            JsonData::Fail(context + ".airPopUpSeconds", "must be greater than 0 when airPopUpHeight is used.");
        }
        JsonData::ReadNonNegative(object, "airSlamSpeed", attack.AirSlamSpeed, context);
        JsonData::Read(object, "knockbackSeconds", attack.KnockbackSeconds, context);
        if (attack.AirSlamSpeed > 0.0f && attack.KnockbackSeconds <= 0.0f)
        {
            JsonData::Fail(context + ".knockbackSeconds", "must be greater than 0 when airSlamSpeed is used.");
        }
        JsonData::Read(object, "shakeDistance", attack.ShakeDistance, context);
        JsonData::Read(object, "shakeSeconds", attack.ShakeSeconds, context);
        JsonData::Read(object, "hitStopSeconds", attack.HitStopSeconds, context);
    }

    void ReadStrength(const Json& object, const char* key, HitStrength& strength, const std::string& context)
    {
        JsonData::ReadEnum(object, key, strength, {{"None", HitStrength::None},
            {"Light", HitStrength::Light}, {"Medium", HitStrength::Medium}, {"Heavy", HitStrength::Heavy}}, context);
    }

    const char* GetStrengthName(HitStrength strength)
    {
        constexpr const char* kStrengths[] = {"None", "Light", "Medium", "Heavy"};
        return kStrengths[static_cast<int>(strength)];
    }

    void Write(nlohmann::ordered_json& object, const AttackSettings& attack)
    {
        object["damage"] = attack.Damage;
        object["type"] = (attack.Type == AttackType::Melee) ? "Melee" : "Ranged";
        object["strength"] = GetStrengthName(attack.Strength);
        object["knockbackSpeed"] = JsonData::Number(attack.KnockbackSpeed);
        object["launchSpeed"] = JsonData::Number(attack.LaunchSpeed);
        object["airPopUpHeight"] = JsonData::Number(attack.AirPopUpHeight);
        object["airPopUpSeconds"] = JsonData::Number(attack.AirPopUpSeconds);
        object["airSlamSpeed"] = JsonData::Number(attack.AirSlamSpeed);
        object["knockbackSeconds"] = JsonData::Number(attack.KnockbackSeconds);
        object["shakeDistance"] = JsonData::Number(attack.ShakeDistance);
        object["shakeSeconds"] = JsonData::Number(attack.ShakeSeconds);
        object["hitStopSeconds"] = JsonData::Number(attack.HitStopSeconds);
    }
}
