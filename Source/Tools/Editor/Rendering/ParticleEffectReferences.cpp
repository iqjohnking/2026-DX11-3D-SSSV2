#include "Tools/Editor/Rendering/ParticleEffectReferences.h"

#include <array>
#include <string_view>

#include "Scene/Stage/StageWeather.h"
#include "Tools/Editor/SettingNameReferences.h"

namespace
{
    // 値にエフェクト名を書く鍵。値が名前と一致したときだけ参照とみなし、効果音などの同名には触れない。
    // shortcut: 鍵を手で写している。設定ファイルにエフェクト名を書く鍵を足したら、ここにも足す。
    constexpr std::array<std::string_view, 13> kEffectKeys = {
        "hitEffect", "killHitEffect", "muzzleEffect", "dustEffect", "rushEffect", "smokeEffect", "rodArcEffect", "rodChargeEffect",
        "deathEffect", "dischargeEffect", "effect", "landing", "dash"};
    // 動作イベントは "Effect:<名前>" と書く。
    constexpr SettingNameReferences::Format kFormat = {kEffectKeys, "Effect:", "particles.json"};
}

const char* ParticleEffectReferences::FindCodeUser(const std::string& effectName)
{
    // 天候の粒子だけがコードで決まる。ほかは設定ファイルの名前で選ぶ。
    for (const StageWeatherType& weather : kStageWeatherTypes)
    {
        if (weather.ParticlePreset && effectName == weather.ParticlePreset) return "StageWeather.h";
    }
    return nullptr;
}

std::vector<std::string> ParticleEffectReferences::FindFileReferences(const std::string& effectName)
{
    return SettingNameReferences::FindFileReferences(kFormat, effectName);
}

bool ParticleEffectReferences::RenameInFiles(const std::map<std::string, std::string>& renames, std::vector<std::string>& outChangedFiles, std::string& error)
{
    return SettingNameReferences::RenameInFiles(kFormat, renames, outChangedFiles, error);
}
