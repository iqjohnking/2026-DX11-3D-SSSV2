#pragma once

#include <string_view>
#if defined(_DEBUG)
#include <functional>
#include <string>
#endif

namespace CharacterEvent
{
    enum class Kind { Sound, Particle, Shot, Shake, Invalid };
    inline constexpr std::string_view kSound = "Sound:";
    inline constexpr std::string_view kParticle = "Effect:";
    inline constexpr std::string_view kShot = "Camera:";
    inline constexpr std::string_view kShake = "Shake";

    Kind GetKind(std::string_view name);
    std::string_view Resource(std::string_view name);
#if defined(_DEBUG)
    /// 粒子のイベントなら、前置きを除いたエフェクト名を visit へ渡す。visit が名前を変えたらイベントの名前へ戻す。
    void VisitEffectName(std::string& eventName, const std::function<void(std::string& effectName)>& visit);
#endif
}
