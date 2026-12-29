#pragma once

#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <imgui.h>

#include "Audio/SoundDefinitionsLoader.h"
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/CharacterEvent.h"
#include "Camera/CameraManager.h"
#include "Tools/Editor/ImGui_GameSettings.h"
#include "Tools/ImGui_SettingsBar.h"

namespace ImGui_CharacterEvents
{
    // SE の名前とエフェクト名・ループ設定は、初回と再読込ボタンでだけ読む。
    struct EventResourceNames
    {
        std::vector<std::string> Sounds;
        std::vector<std::string> OneShotSounds;
        std::vector<std::string> Effects;
        std::map<std::string, bool, std::less<>> LoopingByEffect;
        // 運鏡は共通設定、表情は主役の編集中の設定から取る。
        std::vector<std::string> CameraShots;
        std::vector<std::string> Expressions;
        std::string Error;
        bool IsLoaded = false;
    };

    inline void RefreshShotNames(EventResourceNames& resources)
    {
        resources.CameraShots.clear();
        const auto cameras = CameraManager::GetInstance();
        for (const auto& [name, shot] : cameras->GetShotPresets()) resources.CameraShots.push_back(name);
    }

    inline void LoadEventResourceNames(EventResourceNames& names)
    {
        names = {};
        names.IsLoaded = true;
        std::string error;
        std::vector<SoundDefinition> sounds;
        if (SoundDefinitionsLoader::Load(sounds, error))
        {
            for (const SoundDefinition& sound : sounds)
            {
                if (sound.Settings.Category != SoundCategory::BGM)
                {
                    names.Sounds.push_back(sound.Name);
                    if (!sound.Settings.IsLooping)
                    {
                        names.OneShotSounds.push_back(sound.Name);
                    }
                }
            }
        }
        else
        {
            names.Error = "sounds.json: " + error;
        }
        ParticleEffectLoader::Document particles;
        if (ParticleEffectLoader::LoadDocument(particles, error))
        {
            for (const auto& [name, effect] : particles.Effects)
            {
                ParticleEffectData data;
                if (!ParticleEffectLoader::BuildEffect(particles, name, data, error))
                {
                    names.Error += (names.Error.empty() ? "" : "\n") + std::string("particles.json: ") + error;
                    continue;
                }
                names.Effects.push_back(name);
                names.LoopingByEffect.emplace(name, data.IsLooping);
            }
        }
        else
        {
            names.Error += (names.Error.empty() ? "" : "\n") + std::string("particles.json: ") + error;
        }
    }

    inline EventResourceNames& GetEventResourceNames()
    {
        static EventResourceNames s_Names;
        if (!s_Names.IsLoaded)
        {
            LoadEventResourceNames(s_Names);
        }
        return s_Names;
    }

    // Sound:／Effect: の後ろの名前を、設定ファイルにある名前から選ぶ。設定ファイルにない名前は missing と表示する。
    inline bool SelectEventResource(const char* label, std::string_view prefix, std::string& eventName, const std::vector<std::string>& names)
    {
        const std::string currentResourceName(CharacterEvent::Resource(eventName));
        const bool isKnown = std::find(names.begin(), names.end(), currentResourceName) != names.end();
        std::string comboPreviewText = currentResourceName;
        if (!isKnown)
        {
            if (currentResourceName.empty())
            {
                comboPreviewText = "Select";
            }
            else
            {
                comboPreviewText = currentResourceName + " (missing)";
            }
        }
        bool isChanged = false;
        if (ImGui::BeginCombo(label, comboPreviewText.c_str()))
        {
            for (const std::string& name : names)
            {
                if (ImGui::Selectable(name.c_str(), name == currentResourceName))
                {
                    eventName = std::string(prefix) + name;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    inline bool IsLoopingSound(const std::string& eventName, const EventResourceNames& resources)
    {
        if (CharacterEvent::GetKind(eventName) != CharacterEvent::Kind::Sound) return false;
        const auto name = CharacterEvent::Resource(eventName);
        return std::find(resources.Sounds.begin(), resources.Sounds.end(), name) != resources.Sounds.end() &&
            std::find(resources.OneShotSounds.begin(), resources.OneShotSounds.end(), name) == resources.OneShotSounds.end();
    }

    inline bool DrawSoundPlayback(SoundPlayback& playback, bool isLooping, SoundPlayback loopDefault)
    {
        const bool isRobot = loopDefault == SoundPlayback::UntilAnimationEnd;
        const auto resolved = ResolvePlayback(playback, isLooping, loopDefault);
        const auto label = [](SoundPlayback mode)
        {
            switch (mode)
            {
            case SoundPlayback::OneShot: return "One Shot";
            case SoundPlayback::UntilPhaseEnd: return "Until Phase End";
            case SoundPlayback::UntilActionEnd: return "Until Action End";
            case SoundPlayback::UntilAnimationEnd: return "Until Animation End";
            default: return "Auto";
            }
        };
        const std::string preview = playback == SoundPlayback::Default ?
            std::string("Auto (") + label(resolved) + ")" : label(playback);
        bool changed = false;
        if (ImGui::BeginCombo("Playback", preview.c_str()))
        {
            for (const auto mode : {SoundPlayback::Default, SoundPlayback::OneShot, SoundPlayback::UntilPhaseEnd,
                SoundPlayback::UntilActionEnd, SoundPlayback::UntilAnimationEnd})
            {
                if (isRobot && (mode == SoundPlayback::UntilPhaseEnd || mode == SoundPlayback::UntilActionEnd)) continue;
                if (!isRobot && mode == SoundPlayback::UntilAnimationEnd) continue;
                ImGui::BeginDisabled(isLooping && mode == SoundPlayback::OneShot);
                if (ImGui::Selectable(label(mode), playback == mode) && playback != mode)
                {
                    playback = mode;
                    changed = true;
                }
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("音のループは sounds.json で設定します。ここでは再生を止める時点を選びます。");
        if (isLooping) ImGui::TextDisabled("Looping SE (sounds.json)");
        return changed;
    }

    struct Option
    {
        CharacterEvent::Kind Kind;
        const char* Label;
        std::string_view Prefix;
        std::vector<std::string> EventResourceNames::* Names;
    };

    inline constexpr Option kCommon[] = {
        {CharacterEvent::Kind::Sound, "Sound", CharacterEvent::kSound, &EventResourceNames::Sounds},
        {CharacterEvent::Kind::Particle, "Particle", CharacterEvent::kParticle, &EventResourceNames::Effects},
        {CharacterEvent::Kind::Shot, "Camera Shot", CharacterEvent::kShot, &EventResourceNames::CameraShots},
        {CharacterEvent::Kind::Shake, "Camera Shake", CharacterEvent::kShake, nullptr}
    };

    inline bool SelectCommonType(std::string& name, const EventResourceNames& resources)
    {
        const auto kind = CharacterEvent::GetKind(name);
        for (const Option& option : kCommon)
        {
            const bool isEmpty = option.Names && (resources.*option.Names).empty();
            ImGui::BeginDisabled(isEmpty);
            const bool selected = ImGui::Selectable(option.Label, kind == option.Kind);
            ImGui::EndDisabled();
            if (selected && kind != option.Kind)
            {
                name = option.Prefix;
                if (option.Names) name += (resources.*option.Names).front();
                return true;
            }
        }
        return false;
    }

    inline bool DrawCommonResource(std::string& name, const EventResourceNames& resources)
    {
        const auto kind = CharacterEvent::GetKind(name);
        for (const Option& option : kCommon)
        {
            if (kind == option.Kind && option.Names)
            {
                const bool changed = SelectEventResource(option.Label, option.Prefix, name, resources.*option.Names);
                if (kind == CharacterEvent::Kind::Shot)
                {
                    ImGui_SettingsBar::SameLineIfFits("Edit Shot");
                    if (ImGui::SmallButton("Edit Shot"))
                    {
                        ImGui_GameSettings::OpenCameraShot(std::string(CharacterEvent::Resource(name)));
                    }
                }
                return changed;
            }
        }
        return false;
    }
}
