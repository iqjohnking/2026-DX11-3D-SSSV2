#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Core/Game.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Tools/Editor/Character/ImGui_CharacterEvents.h"
#include "Tools/Editor/Character/ImGui_CombatSettings.h"
#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Rendering/ParticleEffectReferences.h"
#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_NamedList.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"
#include "Tools/ImGui_Tooltip.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr std::array<const char*, 4> kCurves = {"linear", "easeIn", "easeOut", "smoothStep"};
    constexpr std::array<const char*, 2> kVelocityModes = {"AxisRange", "Sphere"};
    constexpr ImVec4 kErrorColor{1.0f, 0.45f, 0.35f, 1.0f};

    // particles.json の編集稿。
    ParticleEffectLoader::Document s_Draft;
    bool s_IsLoadAttempted = false;
    bool s_IsLoaded = false;
    bool s_IsModified = false;
    std::string s_EffectName;
    // 右下で数値を編集する発射元。選んだエフェクトに含まれるものだけ。
    std::string s_EmitterName;
    // 参照先は保存時にまとめて書き換える。
    NamedList::PendingRenames s_PendingRenames;
    ImGui_NamedList::State s_EffectList;
    bool s_IsFocusRequested = false;
    std::string s_RequestedEffect;
    bool s_ResetDetailsScroll = false;
    ImGuiTextFilter s_Filter;
    bool s_HasMatch = true;
    Vector3 s_PreviewOffset{0.0f, 1.0f, 0.0f};
    // 試し再生だけを停止・消去できるように、ゲーム側の発射元とは分けて持つ。
    bool s_PreviewSelected = false;
    bool s_AutoReplay = false;
    float s_ReplayWait = 0.0f;
    std::weak_ptr<PlayableCharacterBase> s_PreviewPlayer;
    std::vector<std::string> s_PreviewEmitters;
    std::unique_ptr<ParticleEffect> s_PreviewEffect;
    // 発射元ごとの確認エラー。エラーのある発射元は世界へ反映しない。
    std::map<std::string, std::string> s_EmitterErrors;

    void SelectEffect(const std::string& name)
    {
        if (s_EffectName != name)
        {
            ImGui_ParticleEffects::StopPreview();
            s_EffectName = name;
            s_PreviewSelected = false;
            s_EmitterName.clear();
        }
        s_ResetDetailsScroll = true;
    }

    // ----- 編集稿とファイル -----
    bool LoadDraft(std::string& message)
    {
        ParticleEffectLoader::Document document;
        if (!ParticleEffectLoader::LoadDocument(document, message)) return false;

        ImGui_ParticleEffects::StopPreview();
        s_PreviewSelected = false;
        s_Draft = std::move(document);
        s_EmitterErrors.clear();
        s_IsLoaded = true;
        s_IsModified = false;
        s_PendingRenames.Reset(s_Draft.Effects);
        if (!s_Draft.Effects.contains(s_EffectName))
        {
            s_EffectName.clear();
        }
        if (!s_Draft.Emitters.contains(s_EmitterName))
        {
            s_EmitterName.clear();
        }
        return true;
    }

    // 変えた発射元の設定を確認し、通れば同じ定義で作った世界の発射元（試し再生も含む）へすぐ反映する。
    void ApplyEmitterSettings(const ParticleEmitterData& emitter)
    {
        s_IsModified = true;
        std::string error;
        if (!ParticleEffectLoader::CheckEmitterData(emitter, error) ||
            !ParticleManager::GetInstance()->ReloadEmitterDefinitions({{emitter.Name, emitter}}, false, error))
        {
            s_EmitterErrors[emitter.Name] = error;
            return;
        }
        s_EmitterErrors.erase(emitter.Name);
    }

    // ----- 入力部品 -----
    bool Tooltip(bool isChanged, const char* description)
    {
        ImGui_Tooltip::Show(description);
        return isChanged;
    }

    bool OpenSection(const char* label, const char* description, ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_None)
    {
        const bool isOpen = ImGui::TreeNodeEx(label, flags);
        ImGui_Tooltip::Show(description);
        return isOpen;
    }

    // 見出しと要約を分けて、値が変わっても開閉状態を保つ。
    bool OpenModule(const char* title, const char* description, const std::string& summary, ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_None)
    {
        const bool open = ImGui::TreeNodeEx(title, flags | ImGuiTreeNodeFlags_SpanAvailWidth);
        if (!open && ImGui::IsItemVisible())
        {
            const ImVec2 left = ImGui::GetItemRectMin();
            const ImVec2 right = ImGui::GetItemRectMax();
            const float start = left.x + ImGui::GetTreeNodeToLabelSpacing() + ImGui::CalcTextSize(title).x + ImGui::GetStyle().ItemSpacing.x;
            if (right.x - start > ImGui::GetFontSize())
            {
                const ImVec2 size = ImGui::CalcTextSize(summary.c_str());
                const ImVec2 pos(std::max(start, right.x - size.x), left.y + (right.y - left.y - size.y) * 0.5f);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), pos, right, right.x, right.x, summary.c_str(), nullptr, &size);
                ImGui::PopStyleColor();
            }
        }
        ImGui_Tooltip::Show(description, summary.c_str());
        return open;
    }

    bool OpenAdvanced(bool active, const char* description)
    {
        return OpenSection(active ? "Advanced (active)###Advanced" : "Advanced###Advanced", description);
    }

    std::string RangeText(float minimum, float maximum)
    {
        if (minimum == maximum) return std::format("{:.3g}", minimum);
        return std::format("{:.3g}~{:.3g}", minimum, maximum);
    }

    // 最小値と最大値を同じ行に表示する。
    template <typename T>
    bool DrawRange(const char* label, T& minValue, T& maxValue, float speed, T lower, T upper,
        ImGuiDataType type, const char* minFormat, const char* maxFormat, const char* description)
    {
        const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
        const float width = (ImGui::CalcItemWidth() - gap) * 0.5f;
        T minimum = minValue;
        T maximum = maxValue;
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(width);
        bool isChanged = Tooltip(ImGui::DragScalar("##Min", type, &minimum, speed, &lower, &upper, minFormat, ImGuiSliderFlags_AlwaysClamp), description);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(width);
        isChanged |= Tooltip(ImGui::DragScalar("##Max", type, &maximum, speed, &lower, &upper, maxFormat, ImGuiSliderFlags_AlwaysClamp), description);
        ImGui::SameLine(0.0f, gap);
        ImGui::TextUnformatted(label);
        ImGui_Tooltip::Show(description);
        ImGui::PopID();
        if (isChanged)
        {
            minValue = minimum;
            maxValue = std::max(minimum, maximum);
        }
        return isChanged;
    }

    bool FloatRange(const char* label, float& minValue, float& maxValue, float speed, float lower, float upper, const char* description)
    {
        return DrawRange(label, minValue, maxValue, speed, lower, upper, ImGuiDataType_Float, "Min %.3f", "Max %.3f", description);
    }

    template <typename T, std::size_t N>
    bool EnumCombo(const char* label, T& value, const std::array<const char*, N>& names, const char* tooltip)
    {
        const int current = static_cast<int>(value);
        bool isChanged = false;
        if (ImGui::BeginCombo(label, names[current]))
        {
            for (int index = 0; index < static_cast<int>(N); ++index)
            {
                if (ImGui::Selectable(names[index], index == current) && index != current)
                {
                    value = static_cast<T>(index);
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui_Tooltip::Show(tooltip);
        return isChanged;
    }

    // 入力中は編集稿だけを変え、入力を終えたときに true を返す（途中の文字で素材を読みに行かない）。
    bool EditPath(const char* label, std::string& value, const char* tooltip)
    {
        std::array<char, 512> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
        if (ImGui::InputText(label, buffer.data(), buffer.size()))
        {
            value = buffer.data();
        }
        const bool isCommitted = ImGui::IsItemDeactivatedAfterEdit();
        ImGui_Tooltip::Show(tooltip);
        return isCommitted;
    }

    // ----- 試し再生 -----
    void PlayOnPlayer(const PlayableCharacterBase& player)
    {
        const Transform& transform = player.GetWorldTransform();
        const Vector3& angles = transform.GetRotation();
        s_PreviewEffect->SetRotation(Quaternion::CreateFromYawPitchRoll(angles.y, angles.x, angles.z));
        s_PreviewEffect->Play(Vector3::Transform(s_PreviewOffset, transform.GetMatrix()));
        // 短い斬撃や閃光でも、一回ごとの境目が分かるようにする。
        s_ReplayWait = 0.25f;
    }

    void StartPreview(SceneEditor& editor, const std::shared_ptr<PlayableCharacterBase>& player,
        const std::vector<std::string>& names)
    {
        // 試し再生の構成だけを絞る。編集稿と共有先は変更せず、通常と同じ検証を通す。
        ParticleEffectLoader::Document preview;
        preview.Effects[s_EffectName].EmitterNames = names;
        for (const std::string& name : names)
        {
            const auto found = s_Draft.Emitters.find(name);
            if (found != s_Draft.Emitters.end()) preview.Emitters.emplace(*found);
        }
        ParticleEffectData data;
        std::string error;
        auto effect = std::make_unique<ParticleEffect>();
        if (!ParticleEffectLoader::BuildEffect(preview, s_EffectName, data, error) || !effect->Initialize(data, error))
        {
            ImGui_ParticleEffects::StopPreview();
            editor.SetMessage(error);
            return;
        }
        ImGui_ParticleEffects::StopPreview();
        s_PreviewEffect = std::move(effect);
        s_PreviewPlayer = player;
        s_PreviewEmitters = names;
        PlayOnPlayer(*player);
    }

    void DrawPreview(SceneEditor& editor, const std::shared_ptr<PlayableCharacterBase>& player,
        const std::vector<std::string>& allNames)
    {
        if (allNames.size() > 1)
        {
            int mode = s_PreviewSelected ? 1 : 0;
            ImGui::SetNextItemWidth(std::min(210.0f, ImGui::GetContentRegionAvail().x * 0.7f));
            if (ImGui::Combo("Preview", &mode, "Full effect\0Selected emitter\0"))
            {
                s_PreviewSelected = mode == 1;
            }
            ImGui::SetItemTooltip("試し再生だけを選択中の発射元に絞ります。共有する発射元の編集は他の効果にも反映されます。");
        }
        else
        {
            s_PreviewSelected = false;
        }
        std::vector<std::string> selected;
        if (s_PreviewSelected)
        {
            if (std::find(allNames.begin(), allNames.end(), s_EmitterName) == allNames.end())
            {
                s_EmitterName = allNames.front();
            }
            selected.push_back(s_EmitterName);
            ImGui::TextWrapped("Only: %s", s_EmitterName.c_str());
        }
        const auto& names = s_PreviewSelected ? selected : allNames;
        const bool paused = editor.IsEnabled() && !editor.IsSimulationEnabled();
        const bool canPlay = player && !paused && !names.empty();
        bool continuous = false;
        for (const std::string& name : names)
        {
            const auto emitter = s_Draft.Emitters.find(name);
            if (emitter != s_Draft.Emitters.end() && emitter->second.Settings.HasContinuousEmission())
            {
                continuous = true;
                break;
            }
        }

        // 数値は編集中に反映される。発射元の構成や連続発射の有無が変わったときだけ作り直す。
        const bool targetChanged = s_PreviewEmitters != names;
        if (s_PreviewEffect && (!player || names.empty() || s_PreviewPlayer.lock() != player || (paused && targetChanged)))
        {
            ImGui_ParticleEffects::StopPreview();
        }
        if (canPlay && s_PreviewEffect)
        {
            if (targetChanged || s_PreviewEffect->IsEmissionEnabled() != continuous)
            {
                StartPreview(editor, player, names);
            }
            else if (!continuous && !s_PreviewEffect->IsPlaying())
            {
                if (!s_AutoReplay) ImGui_ParticleEffects::StopPreview();
                else
                {
                    s_ReplayWait -= ImGui::GetIO().DeltaTime;
                    if (s_ReplayWait <= 0.0f) PlayOnPlayer(*player);
                }
            }
        }

        ImGui::BeginDisabled(!canPlay);
        ImGui::BeginDisabled(s_PreviewEffect != nullptr);
        if (ImGui::Button("Play")) StartPreview(editor, player, names);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("編集中のエフェクトを主役の位置で再生します。");
        ImGui_SettingsBar::SameLineIfFits("Restart");
        if (ImGui::Button("Restart")) StartPreview(editor, player, names);
        ImGui::SetItemTooltip("試し再生の粒子だけを消して、最初から再生します。");
        ImGui::EndDisabled();
        ImGui_SettingsBar::SameLineIfFits("Stop");
        ImGui::BeginDisabled(!s_PreviewEffect);
        if (ImGui::Button("Stop")) ImGui_ParticleEffects::StopPreview();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("試し再生と自動リプレイを止め、試し再生の粒子だけを消します。");
        if (!continuous)
        {
            ImGui_SettingsBar::SameLineIfFits("[ ] Auto replay");
            ImGui::BeginDisabled(!canPlay);
            ImGui::Checkbox("Auto replay", &s_AutoReplay);
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Play で開始し、最後の粒子が消えた後にもう一度再生します。保存されません。");
        }
        if (paused) ImGui::TextWrapped("Paused in Edit mode. Press F5 to preview.");
        else if (!player) ImGui::TextDisabled("Preview requires a player.");
    }

    // ----- 発射元の各設定 -----

    bool DrawEmission(ParticleEmitterData& emitter)
    {
        ParticleEmitterSettings& s = emitter.Settings;
        bool isChanged = false;
        enum class Mode { Burst, Continuous, Both };
        constexpr std::array<const char*, 3> kModes = {"Burst", "Continuous", "Burst + Continuous"};
        Mode mode = Mode::Burst;
        if (s.HasContinuousEmission())
        {
            mode = emitter.BurstCount > 0 ? Mode::Both : Mode::Continuous;
        }
        std::string summary;
        if (emitter.BurstCount > 0) summary = std::format("Burst {}", emitter.BurstCount);
        if (s.HasContinuousEmission())
        {
            if (!summary.empty()) summary += " + ";
            if (s.SpawnCountMin == s.SpawnCountMax) summary += std::format("Repeat {}", s.SpawnCountMax);
            else summary += std::format("Repeat {}~{}", s.SpawnCountMin, s.SpawnCountMax);
            summary += std::format(" / {:.3g}s", s.SpawnInterval);
        }
        summary += " | Life " + RangeText(s.LifeTimeMin, s.LifeTimeMax) + "s";
        if (!OpenModule("Emission", "粒子を出す個数、間隔、寿命と表示までの待ち時間を調整します。", summary, ImGuiTreeNodeFlags_DefaultOpen))
        {
            return false;
        }
        if (EnumCombo("Emission mode", mode, kModes,
            "最初の一回、繰り返し、または両方を選びます。繰り返す発射元があれば、効果は停止するまで続きます。"))
        {
            if (mode == Mode::Continuous) emitter.BurstCount = 0;
            else if (emitter.BurstCount == 0) emitter.BurstCount = 1;
            if (mode == Mode::Burst)
            {
                s.SpawnInterval = 0.0f;
                s.SpawnCountMin = 0;
                s.SpawnCountMax = 0;
            }
            else
            {
                if (s.SpawnInterval <= ParticleEmitterSettings::kSpawnIntervalThreshold) s.SpawnInterval = 0.1f;
                if (s.SpawnCountMax == 0) s.SpawnCountMin = s.SpawnCountMax = 1;
            }
            isChanged = true;
        }
        if (mode != Mode::Continuous)
        {
            int burstCount = static_cast<int>(emitter.BurstCount);
            if (Tooltip(ImGui::DragInt("Particles per trigger", &burstCount, 0.2f, 1, 10000, "%d", ImGuiSliderFlags_AlwaysClamp),
                "呼び出しを受けたときや、試し再生を始めたときに一度に出す粒子の数です。繰り返す効果でも最初にこの個数を使います。"))
            {
                emitter.BurstCount = static_cast<std::size_t>(burstCount);
                isChanged = true;
            }
        }
        if (mode != Mode::Burst)
        {
            isChanged |= Tooltip(ImGui::DragFloat("Repeat every (s)", &s.SpawnInterval, 0.005f, 0.001f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "繰り返し発射の間隔です。");
            isChanged |= DrawRange("Particles per repeat", s.SpawnCountMin, s.SpawnCountMax, 0.2f, 0, 10000,
                ImGuiDataType_S32, "Min %d", "Max %d", "発射ごとにこの範囲から個数を選びます。繰り返しを止めるには Burst を選びます。");
            if (s.SpawnCountMax == 0) s.SpawnCountMax = 1;
        }
        ImGui::SeparatorText("Lifetime");
        isChanged |= FloatRange("Lifetime (s)", s.LifeTimeMin, s.LifeTimeMax, 0.005f, 0.001f, 60.0f,
            "粒子が現れてから消えるまでの秒数です。この間に色や大きさが変化します。");
        isChanged |= FloatRange("Start delay (s)", s.SpawnDelayMin, s.SpawnDelayMax, 0.005f, 0.0f, 10.0f,
            "発生の指示を受けてから粒子が現れるまでの待ち時間です。寿命には含みません。");
        if (OpenAdvanced(s.MaxParticles != s_Draft.EmitterDefaults.Settings.MaxParticles, "表示待ちを含む粒子数の上限です。"))
        {
            int maxParticles = static_cast<int>(s.MaxParticles);
            if (Tooltip(ImGui::DragInt("Max particles", &maxParticles, 0.5f, 1, 100000, "%d", ImGuiSliderFlags_AlwaysClamp),
                "同じ発生元から同時に出せる粒子の上限です。表示を待っている粒子も含みます。空きがなければ新しい粒子は出ません。"))
            {
                s.MaxParticles = static_cast<std::size_t>(maxParticles);
                isChanged = true;
            }
            ImGui::TreePop();
        }
        if (emitter.BurstCount > s.MaxParticles ||
            (mode != Mode::Burst && s.SpawnCountMax > static_cast<int>(s.MaxParticles)))
        {
            ImGui::TextWrapped("One emission can exceed the particle limit.");
            ImGui_Tooltip::Show("一度に出す数が上限を超える設定です。実際の発生数は、上限までの空きに収まる数になります。");
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawColorAndBlending(ParticleEmitterSettings& s)
    {
        const std::string summary = std::format("{} | Alpha {:.3g}", s.IsAdditive ? "Additive" : "Alpha blend", s.StartColor.w);
        if (!OpenModule("Color & Blending", "色、透明度、背景との合成、輪郭を調整します。",
            s.FadeOutStart < 1.0f ? summary + std::format(" -> {:.3g}", s.EndColor.w) : summary))
        {
            return false;
        }

        ImGui::SeparatorText("Color (RGB)");
        ImGui_Tooltip::Show("色は粒子の寿命全体で変わります。色と透明度の開始値・終了値は、次に出る粒子から反映されます。試すときは再生し直します。");
        constexpr ImGuiColorEditFlags kColorFlags = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_HDR;
        bool isChanged = Tooltip(ImGui::ColorEdit3("Start color", &s.StartColor.x, kColorFlags),
            "現れたときの色です。RGB は 1 を超える値も入力できます。");
        isChanged |= Tooltip(ImGui::ColorEdit3("End color", &s.EndColor.x, kColorFlags),
            "寿命の終わりの色です。開始時の色から寿命全体を通して変わります。");

        ImGui::SeparatorText("Opacity (Alpha)");
        ImGui_Tooltip::Show("0 は透明、1 は不透明です。開始値と終了値は次に出る粒子から反映されます。");
        isChanged |= Tooltip(ImGui::SliderFloat("Start alpha", &s.StartColor.w, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "フェードインが終わったときの不透明度です。Fade-in end が 0% なら、現れたときからこの値になります。");

        float fadeInPercent = s.FadeInEnd * 100.0f;
        float fadeOutPercent = s.FadeOutStart * 100.0f;
        if (Tooltip(ImGui::SliderFloat("Fade-in end", &fadeInPercent, 0.0f, fadeOutPercent, "%.1f%%", ImGuiSliderFlags_AlwaysClamp),
            "寿命の何パーセントで開始時の不透明度に達するかを指定します。調整できる上限は Fade-out start です。"))
        {
            s.FadeInEnd = std::min(fadeInPercent / 100.0f, s.FadeOutStart);
            isChanged = true;
        }
        if (Tooltip(ImGui::SliderFloat("Fade-out start", &fadeOutPercent, fadeInPercent, 100.0f, "%.1f%%", ImGuiSliderFlags_AlwaysClamp),
            "寿命の何パーセントから終了時の不透明度へ変わり始めるかを指定します。調整できる下限は Fade-in end です。"))
        {
            s.FadeOutStart = std::max(fadeOutPercent / 100.0f, s.FadeInEnd);
            isChanged = true;
        }

        if (s.FadeOutStart < 1.0f)
        {
            isChanged |= Tooltip(ImGui::SliderFloat("End alpha", &s.EndColor.w, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "フェードアウトで向かう不透明度です。Fade-out start が 100% のときは、この値へは変化しません。");
        }
        ImGui::SeparatorText("Blending");
        isChanged |= Tooltip(ImGui::Checkbox("Additive blend", &s.IsAdditive),
            "背景に明るさを足します。炎や火花などの発光に向いています。オフにすると通常の半透明合成になります。");
        const bool canFade = s.FadeOutStart < 1.0f && s.StartColor.w != s.EndColor.w;
        const bool active = (canFade && s.AlphaCurve != ParticleCurve::Linear) || s.SoftDistance > 0.0f || s.IsSandTintEnabled;
        if (OpenAdvanced(active, "フェードアウトの曲線、境界のぼかし、砂の色を調整します。"))
        {
            if (canFade)
            {
                isChanged |= EnumCombo("Fade-out curve", s.AlphaCurve, kCurves,
                    "フェードアウトの進み方です。開始と終了の Alpha が同じ場合や、Fade-out start が 100% の場合は効果がありません。\n"
                    "linear：一定の速さ\neaseIn：変化がゆっくり始まる\neaseOut：初めに大きく変わる\n"
                    "smoothStep：始めと終わりがゆるやか");
            }
            isChanged |= Tooltip(ImGui::DragFloat("Soft edge distance", &s.SoftDistance, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                "壁や床との距離がこの値より近い部分を薄くして、交差線を目立ちにくくします。ワールド単位で、0 で無効です。");
            isChanged |= Tooltip(ImGui::Checkbox("Apply sand tint", &s.IsSandTintEnabled),
                "日没に合わせて砂粒に夜の色を掛けます。色は Sunset で調整します。");
            ImGui::TreePop();
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawAxisScale(const char* title, Vector3& baseScale, ParticleFacing facing)
    {
        ImGui::PushID(title);
        const float rowWidth = ImGui::CalcItemWidth();
        const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
        const bool hasThreeAxes = facing == ParticleFacing::Mesh || facing == ParticleFacing::TriPlane;
        const int axisCount = hasThreeAxes ? 3 : 2;
        const float axisWidth = (rowWidth - gap * (axisCount - 1)) / axisCount;
        const std::array<const char*, 3> labels = {"##X", "##Y", "##Z"};
        const std::array<const char*, 3> formats = hasThreeAxes
            ? std::array<const char*, 3>{"X %.2f", "Y %.2f", "Z %.2f"}
            : std::array<const char*, 3>{"Width %.2f", "Height %.2f", ""};
        const std::array<float*, 3> axes = {&baseScale.x, &baseScale.y, &baseScale.z};
        const char* baseHelp = "板ポリゴンの基準の幅と高さです。抽選した倍率を、幅と高さの両方に掛けます。";
        if (facing == ParticleFacing::Mesh)
        {
            baseHelp = "モデルのローカル X・Y・Z ごとの基準倍率です。抽選した倍率を、すべての軸に同じように掛けます。";
        }
        else if (facing == ParticleFacing::TriPlane)
        {
            baseHelp = "3 枚の板に共通するローカル X・Y・Z ごとの基準の長さです。抽選した倍率を、すべての軸に掛けます。";
        }
        bool isChanged = false;
        for (int axis = 0; axis < axisCount; ++axis)
        {
            ImGui::SetNextItemWidth(axisWidth);
            isChanged |= Tooltip(ImGui::DragFloat(labels[axis], axes[axis], 0.01f, 0.0f, 100.0f, formats[axis], ImGuiSliderFlags_AlwaysClamp), baseHelp);
            ImGui::SameLine(0.0f, gap);
        }
        ImGui::TextUnformatted(title);
        ImGui_Tooltip::Show(baseHelp);
        ImGui::PopID();
        return isChanged;
    }

    // 表示だけ度に変換し、編集していない値には丸め誤差を持ち込まない。
    bool AngleRange(const char* label, float& minRadians, float& maxRadians, float speed, float limitRadians, const char* help)
    {
        const float limit = DirectX::XMConvertToDegrees(limitRadians);
        float low = DirectX::XMConvertToDegrees(minRadians);
        float high = DirectX::XMConvertToDegrees(maxRadians);
        if (!FloatRange(label, low, high, speed, -limit, limit, help)) return false;

        if (low != DirectX::XMConvertToDegrees(minRadians)) minRadians = DirectX::XMConvertToRadians(low);
        if (high != DirectX::XMConvertToDegrees(maxRadians)) maxRadians = DirectX::XMConvertToRadians(high);
        return true;
    }

    bool DrawSizeAndRotation(ParticleEmitterSettings& s)
    {
        const bool isMesh = s.Facing == ParticleFacing::Mesh;
        const bool usesZ = isMesh || s.Facing == ParticleFacing::TriPlane;
        const bool hasAxisScale = s.StartScaleAxes != Vector3::One || s.EndScaleAxes != Vector3::One;
        const auto sizeText = [usesZ, hasAxisScale](float minimum, float maximum, const Vector3& axes)
        {
            if (!hasAxisScale || minimum != maximum) return RangeText(minimum, maximum);
            if (usesZ) return std::format("{:.3g}x{:.3g}x{:.3g}", minimum * axes.x, minimum * axes.y, minimum * axes.z);
            return std::format("{:.3g}x{:.3g}", minimum * axes.x, minimum * axes.y);
        };
        const std::string summary = sizeText(s.StartScaleMin, s.StartScaleMax, s.StartScaleAxes) + " -> " +
            sizeText(s.EndScaleMin, s.EndScaleMax, s.EndScaleAxes);
        if (!OpenModule("Size & Rotation", "大きさと回転を調整します。範囲を指定した場合は軸に掛ける倍率を表示します。", summary))
        {
            return false;
        }

        bool isChanged = FloatRange("Start size", s.StartScaleMin, s.StartScaleMax, 0.01f, 0.0f, 100.0f,
            "発生時の大きさをこの範囲から選びます。各軸の倍率は Axis scale で指定します。");
        isChanged |= FloatRange("End size", s.EndScaleMin, s.EndScaleMax, 0.01f, 0.0f, 100.0f,
            "消えるときの大きさを発生時とは別に選びます。");
        ImGui::Spacing();
        if (s.StartScaleMin != s.StartScaleMax || s.EndScaleMin != s.EndScaleMax || s.StartScaleMin != s.EndScaleMin ||
            s.StartScaleAxes.x != s.EndScaleAxes.x || s.StartScaleAxes.y != s.EndScaleAxes.y ||
            (usesZ && s.StartScaleAxes.z != s.EndScaleAxes.z))
        {
            isChanged |= EnumCombo("Size change curve", s.ScaleCurve, kCurves,
                "発生してから消えるまで、大きさが変化する速さを調整します。\nlinear：一定の速さ\n"
                "easeIn：変化がゆっくり始まる\neaseOut：初めに大きく変わる\nsmoothStep：始めと終わりがゆるやか");
        }
        if (s.Facing == ParticleFacing::Velocity || s.Facing == ParticleFacing::Ground)
        {
            isChanged |= Tooltip(ImGui::DragFloat("Extra length from speed", &s.VelocityStretch, 0.001f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "速さ 1 ワールド単位／秒あたり、板の長さに加える量です。ground では水平の速さを使います。");
        }
        ImGui::SeparatorText("Rotation");
        isChanged |= AngleRange("Start angle (deg)", s.RotationMin, s.RotationMax, 0.5f, 6.3f,
            "現れたときの角度です。板ポリゴンは面の中で、モデルは Y 軸回りに回転します。");
        isChanged |= AngleRange("Spin rate (deg/s)", s.RotationSpeedMin, s.RotationSpeedMax, 2.0f, 100.0f,
            "1 秒あたりに回転する角度です。負の値にすると逆向きに回転します。");
        if (OpenAdvanced(hasAxisScale || (!isMesh && s.IsFrameAspectRatioUsed), "各軸の倍率と画像の縦横比を設定します。"))
        {
            ImGui::SeparatorText("Axis scale");
            isChanged |= DrawAxisScale("At spawn", s.StartScaleAxes, s.Facing);
            isChanged |= DrawAxisScale("At end", s.EndScaleAxes, s.Facing);
            if (!isMesh)
            {
                isChanged |= Tooltip(ImGui::Checkbox("Height x image ratio", &s.IsFrameAspectRatioUsed),
                    "各板の画像の縦方向に、表示中のコマの高さ ÷ 幅を掛けます。横方向の長さはそのままです。");
            }
            ImGui::TreePop();
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawMotion(ParticleEmitterSettings& s)
    {
        std::string summary = kVelocityModes[static_cast<int>(s.VelocityDistribution)];
        if (s.Gravity != 0.0f) summary += std::format(" | Gravity {:.3g}", s.Gravity);
        if (s.Drag != 0.0f) summary += std::format(" | Drag {:.3g}", s.Drag);
        if (!OpenModule("Movement", "初速、重力、抵抗、発生元や地面への追従を調整します。", summary))
        {
            return false;
        }

        bool isChanged = false;
        isChanged |= EnumCombo("Velocity mode", s.VelocityDistribution, kVelocityModes,
            "初速の決め方です。\nAxisRange：X・Y・Z ごとに範囲から選ぶ\n"
            "Sphere：全方向から選ぶ");
        if (s.VelocityDistribution == ParticleVelocityMode::AxisRange)
        {
            ImGui::SeparatorText("Initial velocity (units/s)");
            ImGui_Tooltip::Show("発生元のローカル X・Y・Z について、それぞれの範囲から独立して初速を選びます。");
            isChanged |= FloatRange("Local X", s.VelocityMin.x, s.VelocityMax.x, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル X 方向の初速の範囲です。");
            isChanged |= FloatRange("Local Y", s.VelocityMin.y, s.VelocityMax.y, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル Y 方向の初速の範囲です。");
            isChanged |= FloatRange("Local Z", s.VelocityMin.z, s.VelocityMax.z, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル Z 方向の初速の範囲です。");
        }
        else
        {
            isChanged |= FloatRange("Initial speed", s.SpeedMin, s.SpeedMax, 0.05f, 0.0f, 1000.0f,
                "選ばれた方向に飛ぶときの初速です。単位はワールド単位／秒です。");
        }
        isChanged |= Tooltip(ImGui::DragFloat("Gravity", &s.Gravity, 0.05f, -100.0f, 100.0f, "%.2f"),
            "下向きの加速度です。負の値にすると上向きに加速します。単位はワールド単位／秒²です。");
        isChanged |= Tooltip(ImGui::DragFloat("Drag", &s.Drag, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "速度の減り方です。0 ならこの設定による減速がなく、値が大きいほど早く減速します。");
        if (OpenAdvanced(s.FollowSeconds > 0.0f || s.InheritVelocity > 0.0f || s.IsGroundFollowEnabled,
            "発生元から受け取る速度、発生元と地面への追従を設定します。"))
        {
            isChanged |= Tooltip(ImGui::DragFloat("Follow source (s)", &s.FollowSeconds, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "粒子が発生元の位置の変化についていく秒数です。0 なら発生元が移動しても、出た粒子にはその移動を足しません。");
            isChanged |= Tooltip(ImGui::DragFloat("Inherit velocity", &s.InheritVelocity, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                "発生元に与えられた速度を初速へ足す割合です。命中した相手の吹き飛びや、天気の風などが対象です。0 なら足さず、1 ならそのまま足します。");
            isChanged |= Tooltip(ImGui::Checkbox("Follow ground height", &s.IsGroundFollowEnabled),
                "地面の起伏に沿って粒子の高さを合わせます。骨などに貼り付けて使うエフェクトには効きません。");
            ImGui::TreePop();
        }
        ImGui::TreePop();
        return isChanged;
    }

    // 形状は編集用。保存済みの半径と高さから判定し、種類を選び直したときだけ範囲を変える。
    enum class SpawnShape { Point, Line, Circle, Ring, Cylinder };

    SpawnShape GetSpawnShape(const ParticleEmitterSettings& s)
    {
        const bool hasLength = s.SpawnHeightMin != s.SpawnHeightMax;
        if (s.SpawnRadiusMax == 0.0f) return hasLength ? SpawnShape::Line : SpawnShape::Point;
        if (hasLength) return SpawnShape::Cylinder;
        return s.SpawnRadiusMin > 0.0f ? SpawnShape::Ring : SpawnShape::Circle;
    }

    void SetSpawnShape(ParticleEmitterSettings& s, SpawnShape shape)
    {
        if (shape == SpawnShape::Point || shape == SpawnShape::Line)
        {
            s.SpawnRadiusMin = s.SpawnRadiusMax = 0.0f;
        }
        else
        {
            if (s.SpawnRadiusMax == 0.0f) s.SpawnRadiusMax = 0.5f;
            if (shape == SpawnShape::Circle) s.SpawnRadiusMin = 0.0f;
            if (shape == SpawnShape::Ring && s.SpawnRadiusMin == 0.0f) s.SpawnRadiusMin = s.SpawnRadiusMax;
        }
        if (shape == SpawnShape::Line || shape == SpawnShape::Cylinder)
        {
            if (s.SpawnHeightMin == s.SpawnHeightMax)
            {
                if (s.SpawnHeightMin <= 99.0f) s.SpawnHeightMax += 1.0f;
                else s.SpawnHeightMin -= 1.0f;
            }
        }
        else
        {
            s.SpawnHeightMax = s.SpawnHeightMin;
        }
    }

    bool DrawShape(ParticleEmitterSettings& s)
    {
        constexpr std::array<const char*, 5> kShapes = {"Point", "Line", "Circle", "Ring", "Cylinder"};
        constexpr std::array<const char*, 3> kAxes = {"X", "Y", "Z"};
        SpawnShape shape = GetSpawnShape(s);
        std::string summary = kShapes[static_cast<int>(shape)];
        if (shape != SpawnShape::Point || s.SpawnHeightMin != 0.0f)
        {
            summary += std::format(" | Axis {}", kAxes[static_cast<int>(s.SpawnAxis)]);
        }
        if (s.SpawnRadiusMax > 0.0f) summary += " | R " + RangeText(s.SpawnRadiusMin, s.SpawnRadiusMax);
        if (s.SpawnHeightMin != 0.0f || s.SpawnHeightMax != 0.0f)
        {
            summary += " | H " + RangeText(s.SpawnHeightMin, s.SpawnHeightMax);
        }
        if (!OpenModule("Shape", "発生元を基準に、粒子が生まれる範囲を設定します。", summary)) return false;

        bool isChanged = EnumCombo("Shape type", shape, kShapes,
            "点、線分、円内、円環、円柱から選びます。半径と高さの範囲に応じて種類が変わります。");
        if (isChanged) SetSpawnShape(s, shape);
        if (shape != SpawnShape::Point || s.SpawnHeightMin != 0.0f)
        {
            isChanged |= EnumCombo("Spawn axis", s.SpawnAxis, kAxes,
                "高さを取るローカル軸です。半径はその軸に垂直な面で指定します。初速度や画像の向きは変わりません。");
        }

        if (shape == SpawnShape::Circle)
        {
            isChanged |= Tooltip(ImGui::DragFloat("Radius", &s.SpawnRadiusMax, 0.01f, 0.0f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "中心から指定した半径までの距離を抽選します。");
        }
        else if (shape == SpawnShape::Ring || shape == SpawnShape::Cylinder)
        {
            isChanged |= FloatRange("Radius", s.SpawnRadiusMin, s.SpawnRadiusMax, 0.01f, 0.0f, 100.0f,
                "内半径と外半径を指定します。同じ値にすると円周上に発生します。");
        }
        if (shape == SpawnShape::Line || shape == SpawnShape::Cylinder)
        {
            isChanged |= FloatRange("Height", s.SpawnHeightMin, s.SpawnHeightMax, 0.01f, -100.0f, 100.0f,
                "選んだ軸に沿った始点と終点です。");
        }
        else if (Tooltip(ImGui::DragFloat("Height offset", &s.SpawnHeightMin, 0.01f, -100.0f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "発生位置を選んだ軸に沿ってずらします。"))
        {
            s.SpawnHeightMax = s.SpawnHeightMin;
            isChanged = true;
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawRenderer(ParticleEmitterData& emitter)
    {
        ParticleEmitterSettings& s = emitter.Settings;
        constexpr ParticleFacing kRenderers[] = {ParticleFacing::CameraPlane, ParticleFacing::Cross, ParticleFacing::TriPlane, ParticleFacing::Mesh};
        constexpr ParticleFacing kDirections[] = {ParticleFacing::CameraPlane, ParticleFacing::Directional, ParticleFacing::Velocity, ParticleFacing::Ground};
        int renderer = 0;
        int direction = 0;
        switch (s.Facing)
        {
        case ParticleFacing::Cross: renderer = 1; break;
        case ParticleFacing::TriPlane: renderer = 2; break;
        case ParticleFacing::Mesh: renderer = 3; break;
        case ParticleFacing::Directional: direction = 1; break;
        case ParticleFacing::Velocity: direction = 2; break;
        case ParticleFacing::Ground: direction = 3; break;
        case ParticleFacing::CameraPlane: break;
        }
        constexpr const char* kRendererNames[] = {"Billboard", "Cross", "Tri-plane", "Mesh"};
        constexpr const char* kDirectionNames[] = {"Screen plane", "Directional", "Velocity", "Ground"};
        std::string summary = kRendererNames[renderer];
        if (renderer == 0) summary += std::string(" | ") + kDirectionNames[direction];
        if (!OpenModule("Renderer", "板の枚数と向き、または 3D モデルを選びます。", summary))
        {
            return false;
        }
        bool isChanged = Tooltip(ImGui::Combo("Render type", &renderer, kRendererNames, IM_ARRAYSIZE(kRendererNames)),
            "板 1 枚、直交する 2 枚、直交する 3 枚、3D モデルから選びます。");
        if (isChanged)
        {
            s.Facing = kRenderers[renderer];
            if (s.Facing != ParticleFacing::Mesh) emitter.MeshPath.clear();
        }
        if (renderer == 0)
        {
            if (Tooltip(ImGui::Combo("Facing", &direction, kDirectionNames, IM_ARRAYSIZE(kDirectionNames)),
                "画面と平行、発射方向を画面に投影した角度に合わせる、速度に沿う、地面に寝かせる、のいずれかです。地面への追従は Movement で設定します。"))
            {
                s.Facing = kDirections[direction];
                isChanged = true;
            }
        }
        if (s.Facing == ParticleFacing::Mesh)
        {
            isChanged |= EditPath("Model file", emitter.MeshPath,
                "使う 3D モデルのパスです。モデルの UV を使うため、アトラスは 1×1、余白は 0 にします。");
        }
        else if (s.Facing == ParticleFacing::TriPlane)
        {
            isChanged |= Tooltip(ImGui::DragFloat3("XYZ rotation (deg)", &s.TriPlaneRotationDegrees.x, 0.5f, -180.0f, 180.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp),
                "発生時の向きを基準に、ローカル X・Y・Z 軸まわりの角度を左から指定します。3 枚の板は直角のまま一緒に回ります。");
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawTexture(ParticleEmitterData& emitter)
    {
        ParticleEmitterSettings& s = emitter.Settings;
        using Mode = ParticleTextureMode;
        Mode& mode = s.TextureMode;
        const bool isMesh = s.Facing == ParticleFacing::Mesh;
        const bool hasGrid = s.AtlasColumns > 1 || s.AtlasRows > 1 || s.AtlasPaddingPixels > 0;
        std::array<const char*, 5> modes = {"Static", "Random", "Once", "Loop", "Scroll"};
        const std::string file = emitter.TexturePath.substr(emitter.TexturePath.find_last_of("/\\") + 1);
        const std::string summary = std::format("{} | {}", modes[static_cast<int>(mode)], file);
        if (!OpenModule("Texture & Animation", "画像、アトラスの再生、UV スクロールを調整します。", summary))
        {
            return false;
        }

        bool isChanged = EditPath("Image file", emitter.TexturePath, "粒子に使う画像のパスです。");
        if (hasGrid) modes[static_cast<int>(Mode::Scroll)] = "Scroll (reset atlas)";

        // モデルは自分の UV を使う。板から切り替えた直後も Static に戻せるようにする。
        bool modeChanged = false;
        if (isMesh)
        {
            if (hasGrid)
            {
                ImGui::TextWrapped("Mesh uses its own UV. Reset the atlas or change the renderer back.");
                modeChanged = ImGui::Button("Reset atlas for mesh");
                if (modeChanged) mode = Mode::Static;
            }
            else
            {
                int meshMode = mode == Mode::Scroll ? 1 : 0;
                modeChanged = ImGui::Combo("Texture mode", &meshMode, "Static\0Scroll\0");
                if (modeChanged) mode = meshMode == 1 ? Mode::Scroll : Mode::Static;
            }
        }
        else
        {
            modeChanged = EnumCombo("Texture mode", mode, modes,
                "Static は固定、Random は粒子ごとに 1 コマ、Once は寿命中に一周、Loop は繰り返しです。"
                "Scroll に切り替えると分割と余白をリセットします。");
        }
        if (modeChanged)
        {
            if (!s.PlaysAtlasFrames()) s.FrameOffsetMin = s.FrameOffsetMax = 0.0f;
            if (mode == Mode::Loop)
            {
                if (s.AnimationLoopSeconds <= 0.0f) s.AnimationLoopSeconds = 1.0f;
            }
            else s.AnimationLoopSeconds = 0.0f;

            if (mode == Mode::Scroll || isMesh)
            {
                s.AtlasColumns = s.AtlasRows = 1;
                s.AtlasFrameStart = s.AtlasPaddingPixels = 0;
            }
            if (mode == Mode::Scroll)
            {
                if (s.UvScroll == Vector2::Zero) s.UvScroll = Vector2(0.0f, 1.0f);
            }
            else s.UvScroll = Vector2::Zero;

            if (mode == Mode::Static || mode == Mode::Scroll)
            {
                s.FrameCount = 1;
                s.IsAtlasRowRandom = false;
            }
            else
            {
                if (mode == Mode::Random) s.IsAtlasRowRandom = false;
                if (s.AtlasColumns == 1 && s.AtlasRows == 1) s.AtlasColumns = 2;
                // ランダムに行を選ぶ場合は、選んだ行の中だけで再生する。
                if (s.AtlasColumns < 2) s.IsAtlasRowRandom = false;
                const int available = s.IsAtlasRowRandom ? s.AtlasColumns : s.AtlasColumns * s.AtlasRows;
                if (s.AtlasFrameStart > available - 2) s.AtlasFrameStart = 0;
                if (s.FrameCount == 1) s.FrameCount = available - s.AtlasFrameStart;
            }
            isChanged = true;
        }
        if (mode == Mode::Scroll)
        {
            isChanged |= Tooltip(ImGui::DragFloat2("UV per second", &s.UvScroll.x, 0.01f, -100.0f, 100.0f, "%.3f"),
                "1 秒あたりに画像をずらす UV の量です。端まで進むと画像は繰り返します。"
                "U と V の両方を 0 にするとスクロールが止まります。");
        }
        else if (!isMesh)
        {
            ImGui::SeparatorText("Atlas cells");
            ImGui_Tooltip::Show("1 枚の画像を格子状に分けて使います。");
            isChanged |= Tooltip(ImGui::DragInt("Atlas columns", &s.AtlasColumns, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
                "画像をコマに分けるとき、横に並んでいるコマの数です。");
            isChanged |= Tooltip(ImGui::DragInt("Atlas rows", &s.AtlasRows, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
                "画像をコマに分けるとき、縦に並んでいるコマの数です。");
            if (s.AtlasFrameStart != 0 || (!s.IsAtlasRowRandom && (s.AtlasColumns > 1 || s.AtlasRows > 1)))
            {
                isChanged |= Tooltip(ImGui::DragInt("First frame", &s.AtlasFrameStart, 0.1f, 0, 4095, "%d", ImGuiSliderFlags_AlwaysClamp),
                    "使い始めるコマの番号です。左上を 0 とし、左から右、上の行から下の行へ数えます。"
                    "Pick one random row を使う間は 0 に固定です。");
            }
            if (mode != Mode::Static)
            {
                isChanged |= Tooltip(ImGui::DragInt("Frames to use", &s.FrameCount, 0.1f, 2, 4096, "%d", ImGuiSliderFlags_AlwaysClamp),
                    "最初のコマから連続して使うコマ数です。");
            }
            isChanged |= Tooltip(ImGui::DragInt("Frame inset (px)", &s.AtlasPaddingPixels, 0.1f, 0, 256, "%d", ImGuiSliderFlags_AlwaysClamp),
                "隣のコマの色がにじまないように、各コマの端から内側へ避けるピクセル数です。");
            const bool canPickRow = s.AtlasRows > 1 && s.AtlasFrameStart == 0 && s.FrameCount <= s.AtlasColumns && mode != Mode::Random;
            if (s.IsAtlasRowRandom && !canPickRow)
            {
                s.IsAtlasRowRandom = false;
                isChanged = true;
            }
            if (canPickRow)
            {
                isChanged |= Tooltip(ImGui::Checkbox("Pick one random row", &s.IsAtlasRowRandom),
                    "各粒子がアトラスの行を 1 つ選び、その行の中でコマを再生します。行ごとに違う見た目を並べた画像に使います。\n"
                    "使えるのは、行が複数あり、First frame が 0、Frames to use が Atlas columns 以下で、Random 以外のときです。");
            }
            if (s.PlaysAtlasFrames())
            {
                const float maxOffset = static_cast<float>(s.FrameCount - 1);
                s.FrameOffsetMin = std::min(s.FrameOffsetMin, maxOffset);
                s.FrameOffsetMax = std::min(s.FrameOffsetMax, maxOffset);
                isChanged |= FloatRange("Frame offset", s.FrameOffsetMin, s.FrameOffsetMax, 0.05f, 0.0f, maxOffset,
                    "再生を何コマ先から始めるかを指定します。コマが 1 枚だけの場合や、ランダムに選んだ 1 枚を表示する場合は使いません。");
            }
            if (mode == Mode::Loop)
            {
                isChanged |= Tooltip(ImGui::DragFloat("Loop duration (s)", &s.AnimationLoopSeconds, 0.005f, 0.001f, 60.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                    "アトラスのコマが一周する秒数です。");
            }
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawEmitterSettings(ParticleEmitterData& emitter)
    {
        ImGui::Indent();
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        bool isChanged = DrawEmission(emitter);
        isChanged |= DrawShape(emitter.Settings);
        isChanged |= DrawRenderer(emitter);
        isChanged |= DrawMotion(emitter.Settings);
        isChanged |= DrawSizeAndRotation(emitter.Settings);
        isChanged |= DrawTexture(emitter);
        isChanged |= DrawColorAndBlending(emitter.Settings);
        ImGui::PopItemWidth();
        ImGui::Unindent();
        return isChanged;
    }

    // ----- 発射元の追加 -----
    // 確定するまで編集稿は変えない。
    ImGui_NamedList::NameInput s_EmitterNameInput;
    // 複製元の発射元。空なら白紙から作る。
    std::string s_EmitterSource;

    void RequestEmitterName(const std::string& source, const std::string& initialName)
    {
        s_EmitterSource = source;
        const bool isCopy = !source.empty();
        ImGui_NamedList::OpenNameInput(s_EmitterNameInput, isCopy ? "Copy emitter" : "New blank emitter", isCopy ? "Copy" : "Create",
            ImGui_NamedList::UniqueName(s_Draft.Emitters, initialName));
    }

    void DrawEmitterNamePopup()
    {
        const std::optional<std::string> name = ImGui_NamedList::DrawNameInput(s_EmitterNameInput, nullptr, [](const std::string& input)
        {
            return std::string(s_Draft.Emitters.contains(input) ? "That name is already used." : "");
        });
        if (!name) return;

        ParticleEmitterData emitter = s_Draft.EmitterDefaults;
        if (!s_EmitterSource.empty())
        {
            emitter = s_Draft.Emitters.at(s_EmitterSource);
        }
        else
        {
            // 白紙でも、すぐ試し再生で見えるよう画像と個数だけ入れる。
            emitter.TexturePath = "assets/texture/particle/soft_glow.png";
            emitter.BurstCount = 8;
        }
        emitter.Name = *name;
        s_Draft.Emitters.emplace(*name, std::move(emitter));
        s_Draft.Effects.at(s_EffectName).EmitterNames.push_back(*name);
        s_EmitterName = *name;
        s_IsModified = true;
    }

    // 複製したエフェクトの数値を変えても元に影響しないよう、発射元も複製して付け替える。
    void CopyEmitters(const std::string& sourceEffect, const std::string& newEffect)
    {
        for (std::string& emitterName : s_Draft.Effects.at(newEffect).EmitterNames)
        {
            const auto source = s_Draft.Emitters.find(emitterName);
            if (source == s_Draft.Emitters.end()) continue;

            ParticleEmitterData emitter = source->second;
            // 元のエフェクト名で始まる発射元は、その部分だけを新しい名前にする。
            const std::string baseName = emitterName.starts_with(sourceEffect)
                ? newEffect + emitterName.substr(sourceEffect.size())
                : emitterName + "Copy";
            emitterName = ImGui_NamedList::UniqueName(s_Draft.Emitters, baseName);
            emitter.Name = emitterName;
            s_Draft.Emitters.emplace(emitterName, std::move(emitter));
        }
    }

    // ----- 使っている場所 -----
    using EffectNameVisitor = std::function<void(std::string& effectName)>;

    // エフェクト名を持つ、ほかの画面の編集稿。
    struct EffectNameDraft
    {
        const char* Label;
        void (*Visit)(SceneEditor& editor, const EffectNameVisitor& visit);
    };
    constexpr std::array<EffectNameDraft, 5> kEffectNameDrafts = {{
        {"Unsaved Lucian actions", [](SceneEditor& editor, const EffectNameVisitor& visit) { editor.GetCharacterSettingsEditor().ActionSettings.VisitEffectNames(visit); }},
        {"Unsaved Lucian foot contact effects", [](SceneEditor&, const EffectNameVisitor& visit) { ImGui_LucianSettings::VisitEffectNames(visit); }},
        {"Unsaved enemy animations or bullets", [](SceneEditor&, const EffectNameVisitor& visit) { ImGui_CombatSettings::VisitEffectNames(visit); }},
        {"Unsaved cutscene", [](SceneEditor&, const EffectNameVisitor& visit) { ImGui_StageMechanisms::VisitEffectNames(visit); }},
        {"Unsaved stage", [](SceneEditor& editor, const EffectNameVisitor& visit) { editor.VisitEffectNames(visit); }},
    }};

    // 設定ファイルと、未保存の編集稿の両方から探す。
    std::vector<std::string> FindEffectUsers(SceneEditor& editor, const std::string& savedName)
    {
        std::vector<std::string> users = ParticleEffectReferences::FindFileReferences(savedName);
        if (!users.empty()) return users;

        for (const EffectNameDraft& draft : kEffectNameDrafts)
        {
            bool isUsed = false;
            draft.Visit(editor, [&](std::string& name) { isUsed |= name == savedName; });
            if (isUsed)
            {
                users.push_back(draft.Label);
            }
        }
        return users;
    }

    // 読み込み済みの値も新しい名前へ移す。後の保存で旧名へ戻らず、実行中の主役と演出もそのまま再生できる。
    void RenameLoadedEffects(SceneEditor& editor, Game& game)
    {
        const EffectNameVisitor rename = [](std::string& name) { name = s_PendingRenames.GetCurrentName(name); };
        for (const EffectNameDraft& draft : kEffectNameDrafts)
        {
            draft.Visit(editor, rename);
        }
        SceneDefinitionApplier& objects = game.GetSceneDefinitionApplier();
        objects.RenameEffects(rename);
        if (SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene())
        {
            scene->RenameEffects(rename);
        }
        if (const auto player = std::dynamic_pointer_cast<LucianCharacter>(objects.GetPlayer()))
        {
            player->RenameEffects(rename);
        }
        ParticleManager::GetInstance()->RenameDebugEffects(rename);
    }

    // ----- 左：エフェクト一覧 -----
    void DrawUnusedEmitters()
    {
        // どのエフェクトにも入っていない発射元。自動では消さない。
        std::vector<std::string> unused;
        for (const auto& [name, emitter] : s_Draft.Emitters)
        {
            (void)emitter;
            const bool isUsed = std::any_of(s_Draft.Effects.begin(), s_Draft.Effects.end(), [&](const auto& effect)
            {
                const std::vector<std::string>& names = effect.second.EmitterNames;
                return std::find(names.begin(), names.end(), name) != names.end();
            });
            if (!isUsed) unused.push_back(name);
        }
        if (unused.empty()) return;

        ImGui::SeparatorText("Unused emitters");
        ImGui_Tooltip::Show("どのエフェクトにも入っていない発射元です。Add emitter の Share existing で再び使えます。");
        for (const std::string& name : unused)
        {
            ImGui::PushID(name.c_str());
            if (ImGui::SmallButton("Delete"))
            {
                s_Draft.Emitters.erase(name);
                s_EmitterErrors.erase(name);
                s_IsModified = true;
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopID();
        }
    }

    void DrawEffectList(SceneEditor& editor)
    {
        const ImGui_NamedList::Rules rules{
            .NewName = "NewEffect",
            .DeleteNote = "Its emitters stay in the file and show under Unused emitters.",
            .FindUsers = [&editor](const std::string& name) { return FindEffectUsers(editor, s_PendingRenames.GetSavedName(name)); },
            .FindCodeUser = ParticleEffectReferences::FindCodeUser,
            .Renames = &s_PendingRenames,
        };
        const NamedList::Change change = ImGui_NamedList::DrawButtons(s_EffectList, rules, s_Draft.Effects, s_EffectName);
        if (NamedList::ApplyChange(change, s_Draft.Effects, {}, s_EffectName, &s_PendingRenames))
        {
            s_IsModified = true;
            ImGui_ParticleEffects::StopPreview();
            if (change.Type == NamedList::Action::Duplicate)
            {
                CopyEmitters(change.Name, change.NewName);
            }
            if (change.Type != NamedList::Action::Rename)
            {
                s_PreviewSelected = false;
                s_EmitterName.clear();
                s_ResetDetailsScroll = true;
            }
            // 新しい名前が検索で隠れないようにする。
            if (!s_Filter.PassFilter(s_EffectName.c_str())) s_Filter.Clear();
        }
        ImGui::Separator();
        if (ImGui::BeginChild("Names", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
        {
            for (const auto& [name, effect] : s_Draft.Effects)
            {
                if (!s_Filter.PassFilter(name.c_str())) continue;
                s_HasMatch = true;
                if (ImGui_NamedList::DrawRow(s_EffectList, rules, name, s_EffectName))
                {
                    SelectEffect(name);
                }
            }
            DrawUnusedEmitters();
        }
        ImGui::EndChild();
    }

    // ----- 右：選んだエフェクトの構成 -----
    // emitterName を含む、選択中以外のエフェクト名。
    std::string OtherOwners(const std::string& emitterName)
    {
        std::string owners;
        for (const auto& [ownerName, owner] : s_Draft.Effects)
        {
            if (ownerName == s_EffectName) continue;
            if (std::find(owner.EmitterNames.begin(), owner.EmitterNames.end(), emitterName) == owner.EmitterNames.end()) continue;
            owners += (owners.empty() ? "" : ", ") + ownerName;
        }
        return owners;
    }

    void DrawAddEmitterMenu(ParticleEffectLoader::EffectDefinition& effect)
    {
        if (ImGui::Button("+ Add emitter"))
        {
            ImGui::OpenPopup("AddEmitter");
        }
        ImGui_Tooltip::Show("Copy：既存の発射元を複製して加えます。ほかのエフェクトには影響しません。\n"
            "Share existing：既存の発射元をそのまま加えます。数値を変えると、それを使う全エフェクトが変わります。\n"
            "Blank：初期値の発射元を作って加えます。");
        if (!ImGui::BeginPopup("AddEmitter")) return;

        if (ImGui::BeginMenu("Copy of"))
        {
            for (const auto& [name, emitter] : s_Draft.Emitters)
            {
                (void)emitter;
                if (ImGui::MenuItem(name.c_str()))
                {
                    RequestEmitterName(name, name + "Copy");
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Share existing"))
        {
            for (const auto& [name, emitter] : s_Draft.Emitters)
            {
                (void)emitter;
                if (std::find(effect.EmitterNames.begin(), effect.EmitterNames.end(), name) != effect.EmitterNames.end()) continue;
                if (ImGui::MenuItem(name.c_str()))
                {
                    effect.EmitterNames.push_back(name);
                    s_EmitterName = name;
                    s_IsModified = true;
                }
                const std::string owners = OtherOwners(name);
                ImGui::SetItemTooltip("Used by: %s", owners.empty() ? "(none)" : owners.c_str());
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Blank"))
        {
            RequestEmitterName("", s_EffectName + "Emitter");
        }
        ImGui::EndPopup();
    }

    void DrawComposition(ParticleEffectLoader::EffectDefinition& effect)
    {
        ImGui::SeparatorText("Emitters");
        ImGui_Tooltip::Show("上から順に同じ位置で同時に出ます。時間差は各発射元の Start delay で付けます。");
        if (effect.EmitterNames.empty())
        {
            ImGui::TextColored(kErrorColor, "Add at least one emitter before saving.");
        }
        const float buttonsWidth = ImGui::GetFrameHeight() * 3.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f;
        int moveFrom = -1;
        int moveTo = -1;
        int removeIndex = -1;
        const int count = static_cast<int>(effect.EmitterNames.size());
        for (int index = 0; index < count; ++index)
        {
            const std::string& name = effect.EmitterNames[index];
            ImGui::PushID(index);
            const std::string owners = OtherOwners(name);
            const bool isMissing = !s_Draft.Emitters.contains(name);
            if (isMissing) ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
            const std::string label = name + (owners.empty() ? "" : "  [Shared]") + (s_EmitterErrors.contains(name) ? "  (error)" : "");
            if (ImGui::Selectable(label.c_str(), name == s_EmitterName, ImGuiSelectableFlags_None,
                ImVec2(std::max(1.0f, ImGui::GetContentRegionAvail().x - buttonsWidth), 0.0f)) && !isMissing)
            {
                s_EmitterName = name;
            }
            if (isMissing) ImGui::PopStyleColor();
            if (isMissing)
            {
                ImGui::SetItemTooltip("This emitter is missing from the file.");
            }
            else if (!owners.empty())
            {
                ImGui::SetItemTooltip("Shared: changing its values also changes %s.", owners.c_str());
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(index == 0);
            if (ImGui::ArrowButton("Up", ImGuiDir_Up)) { moveFrom = index; moveTo = index - 1; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(index == count - 1);
            if (ImGui::ArrowButton("Down", ImGuiDir_Down)) { moveFrom = index; moveTo = index + 1; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("X", ImVec2(ImGui::GetFrameHeight(), 0.0f))) removeIndex = index;
            ImGui::SetItemTooltip("Remove from this effect. The emitter itself stays in the file.");
            ImGui::PopID();
        }
        if (moveFrom >= 0)
        {
            std::swap(effect.EmitterNames[moveFrom], effect.EmitterNames[moveTo]);
            s_IsModified = true;
        }
        if (removeIndex >= 0)
        {
            effect.EmitterNames.erase(effect.EmitterNames.begin() + removeIndex);
            s_IsModified = true;
        }
        DrawAddEmitterMenu(effect);
    }

    void DrawEffectDetails(ParticleEffectLoader::EffectDefinition& effect)
    {
        if (ImGui::TreeNode("Preview options"))
        {
            ImGui::DragFloat3("Preview offset", &s_PreviewOffset.x, 0.05f, -10.0f, 10.0f, "%.2f");
            ImGui_Tooltip::Show("主役を基準にした試し再生の位置です。前が -Z、上が +Y です。");
            const std::shared_ptr<ParticleManager> particles = ParticleManager::GetInstance();
            bool isDebugGreen = particles->IsEffectDebugGreen(s_EffectName);
            if (Tooltip(ImGui::Checkbox("Fluorescent green (debug)", &isDebugGreen),
                "選んだエフェクトを蛍光緑で描きます。プレビューとゲーム中の粒子に反映され、設定ファイルには保存されません。"))
            {
                particles->SetEffectDebugGreen(s_EffectName, isDebugGreen);
            }
            ImGui::TreePop();
        }
        if (s_EffectName == "DroneMuzzle")
        {
            ImGui::TextDisabled("Weapon-triggered: count per shot");
            ImGui_Tooltip::Show("無人機が弾を発射するたびに呼び出す効果です。粒子数はこの画面で、射撃間隔は lucian.json の intervalSeconds で調整します。");
        }

        DrawComposition(effect);

        const std::vector<std::string>& names = effect.EmitterNames;
        const auto emitter = s_Draft.Emitters.find(s_EmitterName);
        if (std::find(names.begin(), names.end(), s_EmitterName) == names.end() || emitter == s_Draft.Emitters.end())
        {
            ImGui::TextDisabled("Choose an emitter above to edit its values.");
            return;
        }
        ImGui::SeparatorText(("Emitter: " + s_EmitterName).c_str());
        if (const std::string owners = OtherOwners(s_EmitterName); !owners.empty())
        {
            ImGui::TextWrapped("Shared with: %s", owners.c_str());
        }
        if (DrawEmitterSettings(emitter->second))
        {
            ApplyEmitterSettings(emitter->second);
        }
        if (const auto error = s_EmitterErrors.find(s_EmitterName); error != s_EmitterErrors.end())
        {
            ImGui::TextColored(kErrorColor, "Not applied: %s", error->second.c_str());
        }
    }

    void DrawEffect(SceneEditor& editor, const std::shared_ptr<PlayableCharacterBase>& player)
    {
        const auto effect = s_Draft.Effects.find(s_EffectName);
        if (effect == s_Draft.Effects.end())
        {
            ImGui::TextDisabled("Choose or create an effect.");
            return;
        }

        ImGui::TextUnformatted(s_EffectName.c_str());
        if (const char* codeUser = ParticleEffectReferences::FindCodeUser(s_EffectName))
        {
            ImGui::TextWrapped("Used by name in %s. It cannot be renamed or deleted.", codeUser);
        }

        const auto& names = effect->second.EmitterNames;
        if (names.size() == 1) s_EmitterName = names.front();
        DrawPreview(editor, player, names);
        ImGui::Separator();
        if (std::exchange(s_ResetDetailsScroll, false)) ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
        if (ImGui::BeginChild("Details", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
        {
            ImGui_SettingsBar::PushFieldWidth();
            DrawEffectDetails(effect->second);
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
    }

    // 消したエフェクトが、消したあとに使われていないか確認する。
    bool CheckDeletedEffects(SceneEditor& editor, std::string& error)
    {
        ParticleEffectLoader::Document saved;
        if (!ParticleEffectLoader::LoadDocument(saved, error)) return false;
        for (const auto& [name, effect] : saved.Effects)
        {
            if (s_Draft.Effects.contains(s_PendingRenames.GetCurrentName(name))) continue;

            const std::vector<std::string> users = FindEffectUsers(editor, name);
            if (users.empty()) continue;

            error = "Not saved. Deleted effect \"" + name + "\" is still used by " + users.front() + ".";
            return false;
        }
        return true;
    }

    // 保存してから、改名したエフェクトの参照先を書き換える。
    // 参照先を書き換えられなかったときは改名を覚えたまま未保存に戻し、もう一度 Save で続きから行う。
    bool SaveDraft(SceneEditor& editor, Game& game, std::string& message)
    {
        if (!CheckDeletedEffects(editor, message)) return false;
        if (!ParticleEffectLoader::SaveDocument(s_Draft, message)) return false;

        message = "Saved particle effects.";
        if (!s_PendingRenames.IsEmpty())
        {
            std::vector<std::string> changedFiles;
            std::string error;
            if (!ParticleEffectReferences::RenameInFiles(s_PendingRenames.GetNames(), changedFiles, error))
            {
                s_IsModified = true;
                message = "The renamed effects are saved, but the settings that use them are not updated. Save again. " + error;
                return false;
            }
            RenameLoadedEffects(editor, game);
            for (const std::string& file : changedFiles)
            {
                message += (file == changedFiles.front() ? " Updated the names in " : ", ") + file;
            }
        }
        s_PendingRenames.Reset(s_Draft.Effects);
        s_IsModified = false;
        // ほかの画面の選択肢にも、増減と改名をすぐ出す。
        ImGui_CharacterEvents::LoadEventResourceNames(ImGui_CharacterEvents::GetEventResourceNames());
        return true;
    }
}

// ===== 外部からの要求 =====

void ImGui_ParticleEffects::Open(const std::string& effectName)
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::ParticleEffects) = true;
    s_IsFocusRequested = true;
    s_RequestedEffect = effectName;
}

// ===== 毎フレーム =====

void ImGui_ParticleEffects::Draw(SceneEditor& editor, Game& game)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::ParticleEffects);
    if (!isOpen)
    {
        StopPreview();
        return;
    }

    if (std::exchange(s_IsFocusRequested, false))
    {
        ImGui::SetNextWindowCollapsed(false);
        ImGui::SetNextWindowFocus();
    }
    // 保存済みの配置にこの窓がまだないときは、Game Settings と同じ場所の分頁にする。
    if (const ImGuiWindow* settings = ImGui::FindWindowByName(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::GameSettings));
        settings && settings->DockId != 0)
    {
        ImGui::SetNextWindowDockID(settings->DockId, ImGuiCond_FirstUseEver);
    }
    if (!ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::ParticleEffects), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::End();
        if (!isOpen) StopPreview();
        return;
    }

    std::string message;
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Particles", "All particle effects", ParticleEffectLoader::kPath, ImGui_SettingsBar::kLive, s_IsModified);
    if (action == ImGui_SettingsBar::Action::Save)
    {
        SaveDraft(editor, game, message);
    }
    // 読み直しは編集稿を捨ててファイルの内容に戻し、世界の発射元にも当てる（文字で直した分も入る）。
    if (action == ImGui_SettingsBar::Action::Reload || !s_IsLoadAttempted)
    {
        s_IsLoadAttempted = true;
        if (LoadDraft(message) && action == ImGui_SettingsBar::Action::Reload)
        {
            ParticleManager::GetInstance()->ReloadEmitterDefinitions(s_Draft.Emitters, true, message);
        }
    }
    // 動作イベントはファイル上の名前を持つ。未保存の改名があれば編集稿の名前へ移動する。
    if (s_IsLoaded && !s_RequestedEffect.empty())
    {
        const std::string target = s_PendingRenames.GetCurrentName(s_RequestedEffect);
        if (s_Draft.Effects.contains(target))
        {
            if (!s_Filter.PassFilter(target.c_str())) s_Filter.Clear();
            SelectEffect(target);
            s_EffectList.IsScrollRequested = true;
        }
        else
        {
            SelectEffect("");
            message = "Effect not found in the current draft: " + s_RequestedEffect;
        }
        s_RequestedEffect.clear();
    }
    if (!message.empty())
    {
        editor.SetMessage(message);
    }
    ImGui::TextWrapped("Emitter values apply immediately. Effect changes apply after Save.");
    ImGui_Tooltip::Show("発射元の数値は、同じ発射元で作った世界の発射元にすぐ反映されます。",
        "エフェクトの追加・改名・削除と発射元の増減は、Save で particles.json に書いたあと、作り直した発生元から使われます。");
    if (!editor.GetMessage().empty())
    {
        ImGui::TextWrapped("%s", editor.GetMessage().c_str());
    }
    if (!s_IsLoaded)
    {
        ImGui::TextDisabled("The file could not be read. Fix it and press Reload.");
        ImGui::End();
        return;
    }

    ImGui_SettingsBar::Search(s_Filter, "Search effects...", s_HasMatch, "No matching effects.");
    const bool isStacked = ImGui::GetContentRegionAvail().x < 540.0f;
    const float listHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.36f, 80.0f, 180.0f);
    if (!isStacked)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(150.0f, 0.0f), ImVec2(ImGui::GetContentRegionAvail().x - 280.0f, FLT_MAX));
    }
    const bool isListVisible = isStacked
        ? ImGui::BeginChild("EffectsCompact", ImVec2(0.0f, listHeight), ImGuiChildFlags_Border)
        : ImGui::BeginChild("Effects", ImVec2(230.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_ResizeX);
    if (isListVisible)
    {
        s_HasMatch = false;
        DrawEffectList(editor);
    }
    ImGui::EndChild();
    if (!isStacked)
    {
        ImGui::SameLine();
    }
    if (ImGui::BeginChild("Effect", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        DrawEffect(editor, game.GetSceneDefinitionApplier().GetPlayer());
    }
    ImGui::EndChild();
    DrawEmitterNamePopup();
    ImGui::End();
    if (!isOpen) StopPreview();
}

void ImGui_ParticleEffects::StopPreview()
{
    if (!s_PreviewEffect) return;
    s_PreviewEffect->ClearParticles();
    s_PreviewEffect.reset();
    s_PreviewPlayer.reset();
    s_PreviewEmitters.clear();
    s_ReplayWait = 0.0f;
}

bool ImGui_ParticleEffects::IsModified()
{
    return s_IsModified;
}
