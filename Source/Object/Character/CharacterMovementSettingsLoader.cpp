#include "Object/Character/CharacterMovementSettingsLoader.h"

#include "File/JsonData.h"

namespace CharacterMovementSettingsLoader
{
    void Read(const nlohmann::json& object, CharacterMovementComponent::Settings& settings, const std::string& context)
    {
        JsonData::CheckKeys(object, {"gravity", "weight"}, true, context);
        JsonData::Read(object, "gravity", settings.Gravity, context);
        JsonData::ReadEnum(object, "weight", settings.Weight, {{"None", CharacterWeight::None}, {"Light", CharacterWeight::Light},
            {"Medium", CharacterWeight::Medium}, {"Heavy", CharacterWeight::Heavy}, {"SuperHeavy", CharacterWeight::SuperHeavy}}, context);
    }

    void Write(nlohmann::ordered_json& object, const CharacterMovementComponent::Settings& settings)
    {
        constexpr const char* kWeights[] = {"None", "Light", "Medium", "Heavy", "SuperHeavy"};
        object["gravity"] = JsonData::Number(settings.Gravity);
        object["weight"] = kWeights[static_cast<int>(settings.Weight)];
    }
}
