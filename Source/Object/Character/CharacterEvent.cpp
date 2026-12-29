#include "Object/Character/CharacterEvent.h"

CharacterEvent::Kind CharacterEvent::GetKind(std::string_view name)
{
    if (name == kShake) return Kind::Shake;
    if (Resource(name).empty()) return Kind::Invalid;
    if (name.starts_with(kSound)) return Kind::Sound;
    if (name.starts_with(kParticle)) return Kind::Particle;
    if (name.starts_with(kShot)) return Kind::Shot;
    return Kind::Invalid;
}

std::string_view CharacterEvent::Resource(std::string_view name)
{
    const auto separator = name.find(':');
    return separator == name.npos ? std::string_view{} : name.substr(separator + 1);
}

#if defined(_DEBUG)
void CharacterEvent::VisitEffectName(std::string& eventName, const std::function<void(std::string& effectName)>& visit)
{
    if (GetKind(eventName) != Kind::Particle) return;

    std::string effectName(Resource(eventName));
    visit(effectName);
    eventName = std::string(kParticle) + effectName;
}
#endif
