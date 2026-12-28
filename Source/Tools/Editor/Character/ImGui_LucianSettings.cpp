#include "Tools/Editor/Character/ImGui_LucianSettings.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <memory>
#include <utility>

#include <imgui.h>

#include "Audio/SoundDefinitionsLoader.h"
#include "Camera/CameraManager.h"
#include "Core/EnumTable.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Data/LucianSwordTrailLoader.h"
#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"
#include "Object/Character/Lucian/LucianCharacter.h"

#include "Tools/Editor/Character/LucianSettingsEditor.h"
#include "Tools/Editor/Rendering/ImGui_LucianRenderingSettings.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Editor/ImGui_GameSettings.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_Tooltip.h"

namespace
{
    // ----- 共通の入力部品 -----
    constexpr const char* kPhaseNames[] = {"Main", "Recovery", "Rise", "Hover", "Fall", "Landing", "Charge"};
    constexpr const char* kEndNames[] = {"Animation", "Time", "Grounded", "Input", "TimeAndHold", "Hold", "SlowMotion"};
    using LucianActionTable::kActionSettings;
    using LucianActionTable::kAnimations;

    bool Text(const char* label, std::string& value)
    {
        std::vector<char> buffer(std::max(value.size() + 1, std::size_t{512}), '\0');
        std::copy(value.begin(), value.end(), buffer.begin());
        if (!ImGui::InputText(label, buffer.data(), buffer.size())) return false;

        value = buffer.data();
        return true;
    }

    bool Number(const char* label, float& value)
    {
        return ImGui::InputFloat(label, &value, 0.01f, 0.1f, "%.4f");
    }

    // 直前の項目が使われていなければ、無効表示の上でも理由を出す。
    void ShowUnusedTooltip(bool isUsed)
    {
        if (!isUsed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("Not used by this action.");
        }
    }

    // 選択中の動作が読まない項目は、値を表示したまま入力できなくする。
    bool NumberIf(bool isUsed, const char* label, float& value)
    {
        ImGui::BeginDisabled(!isUsed);
        const bool isChanged = Number(label, value);
        ImGui::EndDisabled();
        ShowUnusedTooltip(isUsed);
        return isChanged;
    }

    bool SliderIf(bool isUsed, const char* label, float& value)
    {
        ImGui::BeginDisabled(!isUsed);
        const bool isChanged = ImGui::SliderFloat(label, &value, 0.0f, 1.0f, "%.4f");
        ImGui::EndDisabled();
        ShowUnusedTooltip(isUsed);
        return isChanged;
    }

    bool SelectAnimation(const char* label, LucianAnimationState& animationState)
    {
        bool isChanged = false;
        if (ImGui::BeginCombo(label, LucianAnimationTransitions::GetAnimationStateName(animationState)))
        {
            for (std::size_t index = 0; index < std::size(kAnimations); ++index)
            {
                if (ImGui::Selectable(kAnimations[index].Name, static_cast<std::size_t>(animationState) == index))
                {
                    animationState = static_cast<LucianAnimationState>(index);
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    // canSelectWholeAction が false なら「動作全体」を選択肢に出さず、未選択は Select phase と表示する。
    bool SelectPhase(const char* label, std::optional<LucianPhase>& phase, const LucianActionSettings& actionSettings, bool canSelectWholeAction = true)
    {
        bool isChanged = false;
        const char* emptyName = canSelectWholeAction ? "Whole action" : "Select phase";
        const char* selected = phase ? kPhaseNames[static_cast<int>(*phase)] : emptyName;
        if (ImGui::BeginCombo(label, selected))
        {
            if (canSelectWholeAction && ImGui::Selectable("Whole action", !phase))
            {
                phase.reset();
                isChanged = true;
            }
            for (const LucianActionPhaseSettings& entry : actionSettings.Phases)
            {
                if (ImGui::Selectable(kPhaseNames[static_cast<int>(entry.Phase)], phase == entry.Phase))
                {
                    phase = entry.Phase;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    bool DrawAttack(AttackSettings& attack)
    {
        bool isChanged = ImGui::InputInt("Damage", &attack.Damage);
        int type = static_cast<int>(attack.Type);
        if (ImGui::Combo("Attack type", &type, "Melee\0Ranged\0"))
        {
            attack.Type = static_cast<AttackType>(type);
            isChanged = true;
        }
        int strength = static_cast<int>(attack.Strength);
        if (ImGui::Combo("Hit strength", &strength, "None\0Light\0Medium\0Heavy\0"))
        {
            attack.Strength = static_cast<HitStrength>(strength);
            isChanged = true;
        }
        isChanged |= Number("Knockback speed", attack.KnockbackSpeed);
        isChanged |= Number("Launch speed", attack.LaunchSpeed);
        isChanged |= Number("Air pop-up height", attack.AirPopUpHeight);
        ImGui::SetItemTooltip("空中の相手に当てたとき、上へ跳ね上げる高さです。0 は跳ね上げません。反撃は最後の一撃だけに使います。");
        isChanged |= Number("Air pop-up seconds", attack.AirPopUpSeconds);
        ImGui::SetItemTooltip("跳ね上げてから元の高さへ戻るまでの時間です。その後は普通に落ちます。");
        isChanged |= Number("Air slam speed", attack.AirSlamSpeed);
        ImGui::SetItemTooltip("空中の相手に当てたとき、真下へ叩き落とす速さです。0 は叩き落としません。Knockback seconds の間だけ続きます。");
        isChanged |= Number("Knockback seconds", attack.KnockbackSeconds);
        isChanged |= Number("Shake distance", attack.ShakeDistance);
        isChanged |= Number("Shake seconds", attack.ShakeSeconds);
        isChanged |= Number("Hit stop seconds", attack.HitStopSeconds);
        ImGui::SetItemTooltip("World freeze on hit for this attack. 0 = the shared value for its hit strength (Hit stop page).");
        return isChanged;
    }

    void FileControls(LucianSettingsEditor& editor, LucianCharacter& character, bool isActionSettings)
    {
        using Command = LucianSettingsEditor::Command;
        const bool isModified = isActionSettings ? editor.IsActionSettingsModified : editor.IsAnimationDefinitionsModified;
        const char* path = isActionSettings ? LucianDataLoader::kCharacterPath : LucianDataLoader::kAnimationDefinitionPath;
        ImGui::BeginDisabled(editor.IsPending());
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("File", "Player (the selected Lucian)", path, ImGui_SettingsBar::kOnApply, isModified);
        ImGui::EndDisabled();
        switch (action)
        {
        case ImGui_SettingsBar::Action::Apply:
            editor.Request(isActionSettings ? Command::ApplyActionSettings : Command::ApplyAnimationDefinitions, character.GetId());
            break;
        case ImGui_SettingsBar::Action::Save:
            editor.Request(isActionSettings ? Command::SaveActionSettings : Command::SaveAnimationDefinitions, character.GetId());
            break;
        case ImGui_SettingsBar::Action::Reload:
            editor.Request(isActionSettings ? Command::ReloadActionSettings : Command::ReloadAnimationDefinitions, character.GetId());
            break;
        case ImGui_SettingsBar::Action::None:
            break;
        }
        ImGui::TextWrapped("Edits stay in a draft. Apply and Save require Lucian to be alive and grounded.");
        ImGui::SetItemTooltip("Apply stops the current action and rebuilds animation and effect resources. Save also writes the settings to disk.");
        if (!editor.Message.empty())
        {
            ImGui::TextWrapped("%s", editor.Message.c_str());
        }
        ImGui::Separator();
    }

    // ----- Combat -----
    LucianCharacterData s_LucianCombat;
    bool s_IsLucianCombatLoaded = false;
    bool s_IsLucianCombatModified = false;
    std::string s_LucianCombatMessage;

    // ----- Appearance -----
    void DrawDroneBulletCamera(SceneEditor& editor)
    {
        ImGui::SeparatorText("Drone bullet distance fade");
        static std::string s_Message;
        static bool s_IsLoadTried = false;
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("DroneBulletCamera", "Player drone bullets", "assets/settings/lucian.json",
            ImGui_SettingsBar::kLive, editor.IsDroneBulletCameraModified());
        // 主役がいない間は中性値のまま保存しないよう、先に設定ファイルから読む。
        if (action == ImGui_SettingsBar::Action::Reload || (!editor.IsDroneBulletCameraLoaded() && !s_IsLoadTried))
        {
            s_IsLoadTried = true;
            editor.ReloadDroneBulletCameraSettings(s_Message);
        }
        if (action == ImGui_SettingsBar::Action::Save && editor.IsDroneBulletCameraLoaded())
        {
            editor.SaveDroneBulletCameraSettings(s_Message);
        }
        if (!s_Message.empty())
        {
            ImGui::TextWrapped("%s", s_Message.c_str());
        }
        if (!editor.IsDroneBulletCameraLoaded()) return;

        ImGui::TextDisabled("Changes apply to newly fired bullets.");
        ImGui::PushID("DroneBulletCamera");
        CameraInteractionSettings settings = editor.GetDroneBulletCameraSettings();
        AlphaDitherParams defaults;
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            defaults = renderer->GetDefaultAlphaDither();
        }
        bool isChanged = ImGui_ModelAppearance::DrawCameraDistanceFade("Bullet distance fade", settings, defaults);
        if (isChanged)
        {
            editor.SetDroneBulletCameraSettings(settings);
        }
        ImGui::PopID();
    }

    // ----- Actions -----
    // この設定を使う動作状態の行。ゲーム本体と同じ表（LucianActionTable::kActionStates）で判定し、一覧を二重に持たない。
    // 状態を持たない設定（Walk／Jog など）は nullptr。
    const LucianActionTable::ActionStateEntry* FindActionStateEntry(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        for (const LucianActionTable::ActionStateEntry& row : LucianActionTable::kActionStates)
        {
            if (row.Settings && &(actionSettingsSet.*row.Settings) == &actionSettings)
            {
                return &row;
            }
        }
        return nullptr;
    }

    // 自身で終わりを決める動作（排他動作）か。接続規則を持てるのはこの動作だけ。
    bool IsExclusiveActionSettings(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        const LucianActionTable::ActionStateEntry* row = FindActionStateEntry(actionSettingsSet, actionSettings);
        return row && row->IsExclusive;
    }

    bool IsAttackActionSettings(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        const LucianActionTable::ActionStateEntry* row = FindActionStateEntry(actionSettingsSet, actionSettings);
        return row && row->AttackShape != LucianActionTable::LucianAttackShape::None;
    }

    // 項目ごとに、ゲーム側がその値を読む動作か。読む箇所（LucianAction_*.cpp など）を変えたらここも合わせる。
    struct FieldUsage
    {
        bool IsMaxSpeedUsed = false;
        bool IsGaitAccelerationUsed = false;
        bool IsTurnRateUsed = false;
        bool IsDroneHold = false;
        bool IsAirDroneBeam = false;
        // 攻撃の値を借りているActionの名前。自身の値を使うなら nullptr。
        const char* SharedAttackName = nullptr;
        bool IsGroundTurnUsed = false;
        bool IsDashCurveUsed = false;
        bool IsTimeoutUsed = false;
        bool IsDirectionMemoryUsed = false;
        bool IsRootMotionDelayUsed = false;
        bool IsDirectionDotUsed = false;
        bool IsTurnSecondsUsed = false;
        bool IsJumpVelocityUsed = false;
        bool IsJumpGraceUsed = false;
        bool IsAttack = false;
        // 地上攻撃の揮刀は、段階の前進距離と前進窓で進む。
        bool IsGroundSwing = false;
        bool IsAirHeavy = false;
        bool IsAirAttack = false;
        bool IsSpin = false;
        bool IsGroundSpin = false;
        bool IsDeath = false;
        bool IsChargeUsed = false;
    };

    bool IsOneOf(const LucianActionSettings& actionSettings, std::initializer_list<const LucianActionSettings*> candidateActionSettings)
    {
        return std::find(candidateActionSettings.begin(), candidateActionSettings.end(), &actionSettings) != candidateActionSettings.end();
    }

    FieldUsage GetFieldUsage(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        FieldUsage usage;
        // 地上移動の速度は Walk／Jog／Run、空中の上限は AirIdle、回避と回転派生は自身の値を読む。
        usage.IsMaxSpeedUsed = IsOneOf(actionSettings, {&actionSettingsSet.Walk, &actionSettingsSet.Jog, &actionSettingsSet.Run, &actionSettingsSet.AirIdle, &actionSettingsSet.DashForward, &actionSettingsSet.DashBackward, &actionSettingsSet.AirDashForward, &actionSettingsSet.AirDashBackward,
            &actionSettingsSet.SpinAttack, &actionSettingsSet.DroneHold, &actionSettingsSet.AirDroneBeam});
        usage.IsGroundTurnUsed = IsOneOf(actionSettings, {&actionSettingsSet.Walk, &actionSettingsSet.Jog, &actionSettingsSet.Run});
        usage.IsGaitAccelerationUsed = usage.IsGroundTurnUsed;
        usage.IsDroneHold = &actionSettings == &actionSettingsSet.DroneHold;
        usage.IsDashCurveUsed = IsOneOf(actionSettings, {&actionSettingsSet.DashForward, &actionSettingsSet.DashBackward, &actionSettingsSet.AirDashForward, &actionSettingsSet.AirDashBackward});
        usage.IsTurnRateUsed = usage.IsGroundTurnUsed || usage.IsDroneHold || usage.IsDashCurveUsed ||
            &actionSettings == &actionSettingsSet.DroneBeam;
        usage.IsTimeoutUsed = &actionSettings == &actionSettingsSet.CombatIdle;
        usage.IsDirectionMemoryUsed = &actionSettings == &actionSettingsSet.Run;
        usage.IsRootMotionDelayUsed = &actionSettings == &actionSettingsSet.RunToStop;
        usage.IsDirectionDotUsed = IsOneOf(actionSettings, {&actionSettingsSet.RunTurn180, &actionSettingsSet.DashForward});
        usage.IsTurnSecondsUsed = IsOneOf(actionSettings, {&actionSettingsSet.AttackA, &actionSettingsSet.AttackB, &actionSettingsSet.AttackC, &actionSettingsSet.HeavyAttack, &actionSettingsSet.AirHeavyAttack,
            &actionSettingsSet.AirAttack, &actionSettingsSet.AirAttackB, &actionSettingsSet.AirAttackC, &actionSettingsSet.LaunchAttack, &actionSettingsSet.SlamAttack});
        usage.IsJumpVelocityUsed = IsOneOf(actionSettings, {&actionSettingsSet.JumpStart, &actionSettingsSet.DoubleJump, &actionSettingsSet.AirAttack, &actionSettingsSet.AirAttackB, &actionSettingsSet.AirAttackC, &actionSettingsSet.AirDroneBeam});
        usage.IsJumpGraceUsed = &actionSettings == &actionSettingsSet.JumpStart;
        usage.IsAttack = IsAttackActionSettings(actionSettingsSet, actionSettings);
        usage.IsGroundSwing = IsOneOf(actionSettings, {&actionSettingsSet.AttackA, &actionSettingsSet.AttackB, &actionSettingsSet.AttackC, &actionSettingsSet.HeavyAttack, &actionSettingsSet.LaunchAttack, &actionSettingsSet.SlamAttack});
        usage.IsAirHeavy = &actionSettings == &actionSettingsSet.AirHeavyAttack;
        usage.IsAirAttack = IsOneOf(actionSettings, {&actionSettingsSet.AirAttack, &actionSettingsSet.AirAttackB, &actionSettingsSet.AirAttackC});
        usage.IsAirDroneBeam = &actionSettings == &actionSettingsSet.AirDroneBeam;
        if (usage.IsAirDroneBeam)
        {
            usage.SharedAttackName = "DroneBeam";
        }
        else if (&actionSettings == &actionSettingsSet.LaunchRiseAttack)
        {
            usage.SharedAttackName = "LaunchAttack";
        }
        usage.IsDeath = &actionSettings == &actionSettingsSet.Dead;
        usage.IsSpin = IsOneOf(actionSettings, {&actionSettingsSet.SpinAttack, &actionSettingsSet.JustEvade});
        usage.IsGroundSpin = &actionSettings == &actionSettingsSet.SpinAttack;
        usage.IsChargeUsed = std::any_of(actionSettings.Phases.begin(), actionSettings.Phases.end(),
            [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
        return usage;
    }

    bool DrawPhases(LucianActionSettings& actionSettings, const FieldUsage& usage)
    {
        bool isChanged = false;
        if (!ImGui::CollapsingHeader("Phases and playback", ImGuiTreeNodeFlags_DefaultOpen)) return false;

        ImGui::TextWrapped("Phase names and end rules belong to the action. Playback ranges use clip ratios.");
        for (LucianActionPhaseSettings& phase : actionSettings.Phases)
        {
            ImGui::PushID(static_cast<int>(phase.Phase));
            if (ImGui::TreeNodeEx(kPhaseNames[static_cast<int>(phase.Phase)], ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Text("Ends: %s", kEndNames[static_cast<int>(phase.End)]);
                isChanged |= SelectAnimation("Animation", phase.Animation);
                isChanged |= Number("Playback speed", phase.Playback.PlaybackSpeed);
                isChanged |= ImGui::SliderFloat("Start clip ratio", &phase.Playback.StartClipRatio, 0.0f, 1.0f, "%.4f");
                isChanged |= ImGui::SliderFloat("Hold clip ratio", &phase.Playback.StopClipRatio, 0.0f, 1.0f, "%.4f");
                if (phase.End == LucianPhaseEnd::SlowMotion)
                {
                    ImGui::TextDisabled("Duration: Just Evade slow seconds (real time)");
                }
                else
                {
                    const char* durationLabel = "Duration setting (sec)";
                    const char* durationTooltip = "The end rule above controls when this phase ends. Some actions also use this value.";
                    if (usage.IsDeath)
                    {
                        durationLabel = "Minimum death duration (sec)";
                        durationTooltip = "The death presentation lasts at least this long and can last longer to cover animation and blending.";
                    }
                    else if (usage.IsDashCurveUsed)
                    {
                        durationLabel = "Max dash duration (sec)";
                        durationTooltip = "Dash can end sooner depending on input.";
                    }
                    else if (phase.End == LucianPhaseEnd::Time)
                    {
                        durationLabel = "Duration (sec)";
                        durationTooltip = "Time from the start of the phase.";
                    }
                    else if (phase.End == LucianPhaseEnd::Animation)
                    {
                        durationLabel = "Max duration (sec)";
                        durationTooltip = "Caps the playback time. 0 uses the configured clip range and playback speed.";
                    }
                    else if (phase.End == LucianPhaseEnd::TimeAndStop)
                    {
                        durationLabel = "Minimum phase duration (sec)";
                        durationTooltip = "The phase ends once both this time from phase start and the hold clip position are reached.";
                    }
                    isChanged |= Number(durationLabel, phase.DurationSeconds);
                    ImGui::SetItemTooltip("%s", durationTooltip);
                }
                isChanged |= ImGui::Checkbox("Allow ledge fall", &phase.IsLedgeFallAllowed);
                const bool isForwardUsed = usage.IsGroundSwing && phase.Phase != LucianPhase::Recovery;
                isChanged |= NumberIf(isForwardUsed, "Forward distance", phase.ForwardDistance);
                isChanged |= SliderIf(isForwardUsed, "Move start clip ratio", phase.MoveStartClipRatio);
                isChanged |= SliderIf(isForwardUsed, "Move end clip ratio", phase.MoveEndClipRatio);
                isChanged |= NumberIf(usage.IsDeath || (usage.IsAirHeavy && phase.Phase == LucianPhase::Rise), "Rise height", phase.RiseHeight);
                isChanged |= NumberIf(usage.IsDroneHold || usage.IsAirAttack || (usage.IsAirDroneBeam && phase.Phase != LucianPhase::Charge) || (usage.IsAirHeavy && (phase.Phase == LucianPhase::Fall || phase.Phase == LucianPhase::Landing)),
                    "Fall speed", phase.FallSpeed);
                isChanged |= NumberIf(usage.IsSpin, "Spin turns", phase.SpinTurns);
                isChanged |= NumberIf(usage.IsGroundSpin, "Spin lean (deg)", phase.SpinLeanDegrees);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        return isChanged;
    }

    // 動作イベントの種類。名前の書式（HitboxOn／HitboxOff／Sound:名前／Effect:名前）は設定ファイルの契約のまま、パネルだけ選択式にする。
    enum class EventKind { HitboxOn, HitboxOff, Sound, Effect, Camera, Expression, Shockwave, Shake, Afterimage, AirHop, Footstep, Invalid };
    constexpr const char* kEventKindNames[] = {
        "Hitbox on", "Hitbox off", "Sound", "Effect: Particle", "Camera: Shot", "Expression",
        "Hitbox: Shockwave", "Camera: Shake", "Effect: Afterimage", "Air attack hop", "Footstep"
    };

    // SE の名前とエフェクト名・ループ設定は、初回と再読込ボタンでだけ読む。
    struct EventResourceNames
    {
        std::vector<std::string> Sounds;
        std::vector<std::string> OneShotSounds;
        std::vector<std::string> Effects;
        std::map<std::string, bool, std::less<>> LoopingByEffect;
        // lucian.json の cameraShots と expressions の名前。編集中の設定から毎回作り直す。
        std::vector<std::string> CameraShots;
        std::vector<std::string> Expressions;
        std::string Error;
        bool IsLoaded = false;
    };

    void LoadEventResourceNames(EventResourceNames& names)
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
                names.Effects.push_back(name);
                names.LoopingByEffect.emplace(name, effect.IsLooping);
            }
        }
        else
        {
            names.Error += (names.Error.empty() ? "" : "\n") + std::string("particles.json: ") + error;
        }
    }

    EventResourceNames& GetEventResourceNames()
    {
        static EventResourceNames s_Names;
        if (!s_Names.IsLoaded)
        {
            LoadEventResourceNames(s_Names);
        }
        return s_Names;
    }

    // 名前の判定は LucianActionSettings の共用関数。ここは選択肢の並びに合わせた種類へ読み替えるだけ。
    EventKind GetEventKind(const std::string& name)
    {
        switch (GetLucianActionEventKind(name))
        {
        case LucianActionEventKind::HitboxOn: return EventKind::HitboxOn;
        case LucianActionEventKind::HitboxOff: return EventKind::HitboxOff;
        case LucianActionEventKind::Sound: return EventKind::Sound;
        case LucianActionEventKind::Footstep: return EventKind::Footstep;
        case LucianActionEventKind::Effect: return EventKind::Effect;
        case LucianActionEventKind::Camera: return EventKind::Camera;
        case LucianActionEventKind::Expression: return EventKind::Expression;
        case LucianActionEventKind::Shockwave: return EventKind::Shockwave;
        case LucianActionEventKind::Shake: return EventKind::Shake;
        case LucianActionEventKind::Afterimage: return EventKind::Afterimage;
        case LucianActionEventKind::AirHop: return EventKind::AirHop;
        default: return EventKind::Invalid;
        }
    }

    std::string MakeDefaultEventName(EventKind kind, const EventResourceNames& resources)
    {
        switch (kind)
        {
        case EventKind::HitboxOn: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::HitboxOn));
        case EventKind::HitboxOff: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::HitboxOff));
        case EventKind::Shockwave: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::Shockwave));
        case EventKind::Shake: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::Shake));
        case EventKind::Afterimage: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::Afterimage));
        case EventKind::AirHop: return std::string(GetLucianActionEventFixedName(LucianActionEventKind::AirHop));
        case EventKind::Sound: return std::string(kLucianSoundEventPrefix) + (resources.Sounds.empty() ? std::string() : resources.Sounds.front());
        case EventKind::Footstep: return std::string(kLucianFootstepEventPrefix) + (resources.OneShotSounds.empty() ? std::string() : resources.OneShotSounds.front());
        case EventKind::Camera: return std::string(kLucianCameraEventPrefix) + (resources.CameraShots.empty() ? std::string() : resources.CameraShots.front());
        case EventKind::Expression: return std::string(kLucianExpressionEventPrefix) + (resources.Expressions.empty() ? std::string() : resources.Expressions.front());
        default: return std::string(kLucianEffectEventPrefix) + (resources.Effects.empty() ? std::string() : resources.Effects.front());
        }
    }

    // 判定は攻撃動作の揮刀中だけ開くため、攻撃以外の動作では Hitbox を選択肢に出さない（既存の値は表示して警告する）。
    bool SelectEventKind(LucianActionEventDefinition& event, bool isAttack, const EventResourceNames& resources)
    {
        const EventKind kind = GetEventKind(event.Name);
        const std::string comboPreviewText = (kind == EventKind::Invalid) ? "Invalid: " + event.Name : kEventKindNames[static_cast<int>(kind)];
        bool isChanged = false;
        if (ImGui::BeginCombo("Event type", comboPreviewText.c_str()))
        {
            for (int index = 0; index < static_cast<int>(std::size(kEventKindNames)); ++index)
            {
                const EventKind option = static_cast<EventKind>(index);
                const bool isHitbox = option == EventKind::HitboxOn || option == EventKind::HitboxOff || option == EventKind::Shockwave;
                if (isHitbox && !isAttack && option != kind)
                {
                    continue;
                }
                if (ImGui::Selectable(kEventKindNames[index], option == kind) && option != kind)
                {
                    event.Name = MakeDefaultEventName(option, resources);
                    if (option != EventKind::Footstep)
                    {
                        event.FootstepDust.clear();
                    }
                    if (option != EventKind::Effect)
                    {
                        event.Offset = DirectX::SimpleMath::Vector3::Zero;
                    }
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    bool SelectFootContactEffect(const char* label, std::string& selectedName, const EventResourceNames& resources)
    {
        if (!ImGui::BeginCombo(label, selectedName.empty() ? "None" : selectedName.c_str())) return false;

        bool isChanged = false;
        if (ImGui::Selectable("None", selectedName.empty()) && !selectedName.empty())
        {
            selectedName.clear();
            isChanged = true;
        }
        for (const auto& [name, isLooping] : resources.LoopingByEffect)
        {
            if (isLooping) continue;
            if (ImGui::Selectable(name.c_str(), selectedName == name) && selectedName != name)
            {
                selectedName = name;
                isChanged = true;
            }
        }
        ImGui::EndCombo();
        return isChanged;
    }

    // Sound:／Effect: の後ろの名前を、設定ファイルにある名前から選ぶ。設定ファイルにない名前は missing と表示する。
    bool SelectEventResource(const char* label, std::string_view prefix, std::string& eventName, const std::vector<std::string>& names)
    {
        const std::string currentResourceName(GetLucianActionEventResourceName(eventName));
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

    // 運鏡・表情の設定へ移るボタン。押した時は outEventToEdit にイベントの名前を入れる。
    void DrawEditPresetButton(const char* label, bool isPresetFound, const std::string& eventName, std::string& outEventToEdit)
    {
        ImGui::BeginDisabled(!isPresetFound);
        if (ImGui::SmallButton(label))
        {
            outEventToEdit = eventName;
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Jump to the shared preset used by this event.");
    }

    bool DrawEvents(LucianActionSettings& actionSettings, bool isAttack,
        const LucianActionSettingsSet& actionSettingsSet, std::string& outEventToEdit)
    {
        if (!ImGui::CollapsingHeader("Events")) return false;

        ImGui::PushID("Events");
        EventResourceNames& resources = GetEventResourceNames();
        // 読み直すと一覧が全て空になるので、下で運鏡と表情を入れる前に行う。
        if (ImGui::Button("Reload sound / effect lists"))
        {
            LoadEventResourceNames(resources);
        }
        resources.CameraShots.clear();
        for (const auto& [name, shot] : actionSettingsSet.CameraShots)
        {
            resources.CameraShots.push_back(name);
        }
        resources.Expressions.clear();
        for (const auto& [name, expression] : actionSettingsSet.Expressions)
        {
            resources.Expressions.push_back(name);
        }
        if (!resources.Error.empty())
        {
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "%s", resources.Error.c_str());
        }
        bool isChanged = false;
        int remove = -1;
        for (std::size_t index = 0; index < actionSettings.Events.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianActionEventDefinition& event = actionSettings.Events[index];
            isChanged |= SelectEventKind(event, isAttack, resources);
            const EventKind kind = GetEventKind(event.Name);
            if (kind == EventKind::Sound)
            {
                isChanged |= SelectEventResource("Sound", kLucianSoundEventPrefix, event.Name, resources.Sounds);
            }
            else if (kind == EventKind::Footstep)
            {
                isChanged |= SelectEventResource("Footstep sound", kLucianFootstepEventPrefix, event.Name, resources.OneShotSounds);
                isChanged |= SelectFootContactEffect("Footstep dust", event.FootstepDust, resources);
            }
            else if (kind == EventKind::Effect)
            {
                isChanged |= SelectEventResource("Particle", kLucianEffectEventPrefix, event.Name, resources.Effects);
                ImGui::SetItemTooltip("このイベントで再生するパーティクルを選びます。");
            }
            else if (kind == EventKind::Camera)
            {
                isChanged |= SelectEventResource("Camera shot", kLucianCameraEventPrefix, event.Name, resources.CameraShots);
                DrawEditPresetButton("Edit shot", actionSettingsSet.CameraShots.contains(GetLucianActionEventResourceName(event.Name)),
                    event.Name, outEventToEdit);
            }
            else if (kind == EventKind::Expression)
            {
                isChanged |= SelectEventResource("Expression", kLucianExpressionEventPrefix, event.Name, resources.Expressions);
                DrawEditPresetButton("Edit expression", actionSettingsSet.Expressions.contains(GetLucianActionEventResourceName(event.Name)),
                    event.Name, outEventToEdit);
            }
            else if (kind == EventKind::Invalid)
            {
                ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "Unknown event name. Choose an event type.");
            }
            else if (!isAttack)
            {
                ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "Hitbox events have no effect outside attack actions.");
            }
            else if (kind == EventKind::HitboxOn && (event.Phase == LucianPhase::Recovery || event.Phase == LucianPhase::Landing))
            {
                ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "The hitbox does not open during Recovery / Landing.");
            }
            int basis = static_cast<int>(event.TimeBasis);
            if (ImGui::Combo("Time basis", &basis, "Action ratio\0Phase ratio\0Phase seconds\0Full clip ratio\0"))
            {
                event.TimeBasis = static_cast<LucianEventTime>(basis);
                event.Time = 0.0f;
                event.Repeat = LucianEventRepeat::Once;
                if (event.TimeBasis == LucianEventTime::ActionRatio)
                {
                    event.Phase.reset();
                }
                else if (!event.Phase && !actionSettings.Phases.empty())
                {
                    event.Phase = actionSettings.Phases.front().Phase;
                }
                isChanged = true;
            }
            if (event.TimeBasis != LucianEventTime::ActionRatio)
            {
                isChanged |= SelectPhase("Phase", event.Phase, actionSettings, false);
            }
            constexpr const char* labels[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            if (event.TimeBasis == LucianEventTime::PhaseSeconds)
            {
                isChanged |= Number(labels[basis], event.Time);
            }
            else
            {
                isChanged |= ImGui::SliderFloat(labels[basis], &event.Time, 0.0f, 1.0f, "%.4f");
            }
            if (event.TimeBasis == LucianEventTime::ClipRatio)
            {
                int repeat = static_cast<int>(event.Repeat);
                if (ImGui::Combo("Repeat", &repeat, "Once\0Each loop\0"))
                {
                    event.Repeat = static_cast<LucianEventRepeat>(repeat);
                    isChanged = true;
                }
                ImGui::TextDisabled("Full clip position; start / hold do not rescale it.");
            }
            if (kind == EventKind::Effect)
            {
                int attach = static_cast<int>(event.Attach);
                if (ImGui::Combo("Attach to", &attach, "Character\0Sword\0"))
                {
                    event.Attach = static_cast<LucianEffectAttach>(attach);
                    isChanged = true;
                }
                ImGui::SetItemTooltip("パーティクルを出す位置の基準を、キャラクターと剣から選びます。");
                isChanged |= ImGui::InputFloat3("Local offset", &event.Offset.x);
                ImGui::SetItemTooltip("選んだ基準から、パーティクルを出す位置をずらします。剣を選んだ場合は、刀身の根元が基準です。");

                const std::string_view effectName = GetLucianActionEventResourceName(event.Name);
                const std::map<std::string, bool, std::less<>>::const_iterator effect = resources.LoopingByEffect.find(effectName);
                const char* lingerHint = "蓄力など、指定した段階が終わってからも、パーティクルが発生し続ける時間です。"
                    "動作そのものが終わるか、中断された時点で発生は止まります。";
                const bool isLingerEnabled = effect != resources.LoopingByEffect.end() && effect->second && event.Phase.has_value();
                if (effect == resources.LoopingByEffect.end())
                {
                    lingerHint = "パーティクルの設定が見つかりません。";
                }
                else if (!effect->second)
                {
                    lingerHint = "一度だけ発生するエフェクトなので、この項目は使いません。";
                }
                else if (!event.Phase.has_value())
                {
                    lingerHint = "発生が終わる基準となる段階を指定したときに使えます。段階を指定しない場合は、動作が終わると発生も止まります。";
                }

                ImGui::BeginDisabled(!isLingerEnabled);
                if (ImGui::InputFloat("Linger seconds", &event.LingerSeconds, 0.05f, 0.1f, "%.2f"))
                {
                    event.LingerSeconds = std::max(event.LingerSeconds, 0.0f);
                    isChanged = true;
                }
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("%s", lingerHint);
            }
            if (ImGui::Button("Remove event"))
            {
                remove = static_cast<int>(index);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0)
        {
            actionSettings.Events.erase(actionSettings.Events.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add event"))
        {
            LucianActionEventDefinition& added = actionSettings.Events.emplace_back();
            added.Name = MakeDefaultEventName(isAttack ? EventKind::HitboxOn : EventKind::Sound, resources);
            isChanged = true;
        }
        ImGui::TextWrapped("Hitbox on/off control a hit window. Hitbox: Shockwave checks an area for one frame. "
            "Sound uses sounds.json; Effect: Particle uses particles.json. "
            "Ratios need fixed durations; use phase seconds for indefinite phases.");
        ImGui::PopID();
        return isChanged;
    }

    // 接続規則の入力と表示名。
    struct TransitionInputName
    {
        LucianTransitionInput Input;
        const char* Name;
    };
    constexpr TransitionInputName kTransitionInputNames[] =
    {
        {LucianTransitionInput::LightAttackPressed, "Attack pressed"},
        {LucianTransitionInput::LightAttackHeld, "Attack held"},
        {LucianTransitionInput::HeavyAttackPressed, "Heavy attack pressed"},
        {LucianTransitionInput::HeavyAttackHeld, "Heavy attack held"},
        {LucianTransitionInput::JumpPressed, "Jump pressed"},
        {LucianTransitionInput::JumpHeld, "Jump held"},
        {LucianTransitionInput::DashPressed, "Dash pressed"},
        {LucianTransitionInput::PodProgramPressed, "Drone program pressed"},
        {LucianTransitionInput::JustEvadeSucceeded, "Just evade succeeded"},
        {LucianTransitionInput::Move, "Move"},
    };
    static_assert(std::size(kTransitionInputNames) == static_cast<std::size_t>(LucianTransitionInput::Move) + 1, "kTransitionInputNames must list every LucianTransitionInput.");
    static_assert(EnumTable::HasUniqueValues(kTransitionInputNames, &TransitionInputName::Input), "kTransitionInputNames must not repeat a LucianTransitionInput.");

    // 未指定（問わない）・true・false の三択。
    bool SelectCondition(const char* label, std::optional<bool>& value, const char* trueName, const char* falseName)
    {
        int selected = 0;
        if (value.has_value())
        {
            selected = (*value) ? 1 : 2;
        }
        const char* names[] = {"Any", trueName, falseName};
        if (!ImGui::Combo(label, &selected, names, 3)) return false;

        value = (selected == 0) ? std::nullopt : std::optional<bool>(selected == 1);
        return true;
    }

    // 接続規則の一覧。上の行ほど優先するため、並び替えもできる。action が nullptr なら通常状態の規則で、時間の範囲を持たない。
    bool DrawTransitions(std::vector<LucianTransitionRule>& rules, const LucianActionSettings* actionSettings)
    {
        bool isChanged = false;
        int remove = -1;
        int moveUp = -1;
        for (std::size_t index = 0; index < rules.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianTransitionRule& rule = rules[index];
            ImGui::Text("#%d", static_cast<int>(index));
            if (ImGui::BeginCombo("Input", EnumTable::Find(kTransitionInputNames, &TransitionInputName::Input, rule.Input).Name))
            {
                for (const auto& [input, name] : kTransitionInputNames)
                {
                    const bool isSelected = input == rule.Input;
                    if (ImGui::Selectable(name, isSelected) && !isSelected)
                    {
                        rule.Input = input;
                        isChanged = true;
                    }
                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            const char* targetName = (rule.Target < LucianActionState::Count) ? LucianActionTable::GetActionStateEntry(rule.Target).Name : "Select";
            if (ImGui::BeginCombo("Target", targetName))
            {
                for (const LucianActionTable::ActionStateEntry& row : LucianActionTable::kActionStates)
                {
                    if (row.IsTransitionTarget && ImGui::Selectable(row.Name, row.ActionState == rule.Target))
                    {
                        rule.Target = row.ActionState;
                        isChanged = true;
                    }
                }
                ImGui::EndCombo();
            }
            if (actionSettings)
            {
                isChanged |= SelectPhase("Timeline", rule.Window.Phase, *actionSettings);
                isChanged |= ImGui::Checkbox("Exclude end ratio", &rule.Window.IsEndExclusive);
                isChanged |= ImGui::SliderFloat(rule.Window.Phase ? "Start phase ratio" : "Start action ratio", &rule.Window.StartRatio, 0.0f, 1.0f, "%.4f");
                isChanged |= ImGui::SliderFloat(rule.Window.Phase ? "End phase ratio" : "End action ratio", &rule.Window.EndRatio, 0.0f, 1.0f, "%.4f");
            }
            isChanged |= SelectCondition("Grounded", rule.IsGrounded, "Grounded", "Airborne");
            isChanged |= SelectCondition("Direction", rule.HasDirection, "With direction", "Without direction");
            const bool isPressed = rule.Input == LucianTransitionInput::LightAttackPressed || rule.Input == LucianTransitionInput::HeavyAttackPressed ||
                rule.Input == LucianTransitionInput::JumpPressed || rule.Input == LucianTransitionInput::DashPressed ||
                rule.Input == LucianTransitionInput::PodProgramPressed;
            const bool isHeld = rule.Input == LucianTransitionInput::LightAttackHeld || rule.Input == LucianTransitionInput::HeavyAttackHeld ||
                rule.Input == LucianTransitionInput::JumpHeld;
            isChanged |= NumberIf(isPressed, "Buffer seconds", rule.BufferSeconds);
            isChanged |= NumberIf(isHeld, "Hold seconds", rule.HoldSeconds);
            if (index > 0 && ImGui::Button("Move up"))
            {
                moveUp = static_cast<int>(index);
            }
            ImGui::SameLine();
            if (ImGui::Button("Remove rule"))
            {
                remove = static_cast<int>(index);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (moveUp > 0)
        {
            std::swap(rules[static_cast<std::size_t>(moveUp)], rules[static_cast<std::size_t>(moveUp) - 1]);
            isChanged = true;
        }
        if (remove >= 0)
        {
            rules.erase(rules.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add rule"))
        {
            LucianTransitionRule& added = rules.emplace_back();
            added.Target = LucianActionState::AttackA;
            // 不定長の段階を持つ動作では動作全体の範囲が使えないため、最初の段階の全体を範囲にする。
            const bool isAnyPhaseIndefinite = actionSettings && std::any_of(actionSettings->Phases.begin(), actionSettings->Phases.end(),
                [](const LucianActionPhaseSettings& phase) { return !phase.IsTimed(); });
            if (isAnyPhaseIndefinite)
            {
                added.Window.Phase = actionSettings->Phases.front().Phase;
            }
            isChanged = true;
        }
        ImGui::TextWrapped("Rules are tried from the top; the first one that starts (or buffers) wins. Buffer seconds keep an early press until "
            "the range opens; hold seconds require the button to stay held while the rule applies.");
        return isChanged;
    }

    // 全動作で共用する設定（運鏡・表情）の見出しを開く。イベントから移ってきた時は、開いてそこまで送る。
    bool BeginSharedPresets(const char* label, bool isJumpRequested)
    {
        if (isJumpRequested)
        {
            ImGui::SetNextItemOpen(true);
        }
        if (!ImGui::CollapsingHeader(label)) return false;

        if (isJumpRequested)
        {
            ImGui::SetScrollHereY(0.0f);
        }
        return true;
    }

    struct SharedPresetSelection
    {
        std::string Name;
        std::string NewName;
    };

    // 共用設定の一覧と、追加・改名・削除。編集する項目を借用で返し、選択がなければ nullptr。
    // 名前を変えると、参照しているイベントの名前も書き換える。
    template <class T>
    T* DrawSharedPresetList(std::map<std::string, T, std::less<>>& presets, std::string_view eventPrefix, const T& newPreset,
        LucianActionSettingsSet& actionSettingsSet, const std::string& nameToEdit, SharedPresetSelection& selection, bool& outIsChanged)
    {
        using Iterator = typename std::map<std::string, T, std::less<>>::iterator;
        const bool isJumpRequested = !nameToEdit.empty();
        if (isJumpRequested)
        {
            selection.Name = nameToEdit;
        }
        if (ImGui::BeginListBox("##Presets", ImVec2(-FLT_MIN, 5.0f * ImGui::GetTextLineHeightWithSpacing())))
        {
            for (const auto& [name, preset] : presets)
            {
                if (ImGui::Selectable(name.c_str(), name == selection.Name))
                {
                    selection.Name = name;
                }
                if (isJumpRequested && name == nameToEdit)
                {
                    ImGui::SetScrollHereY(0.5f);
                }
            }
            ImGui::EndListBox();
        }
        Text("Name", selection.NewName);
        const bool isNewNameFree = !selection.NewName.empty() && !presets.contains(selection.NewName);
        const Iterator selected = presets.find(selection.Name);
        ImGui::BeginDisabled(!isNewNameFree);
        if (ImGui::Button("Add"))
        {
            presets[selection.NewName] = newPreset;
            selection.Name = selection.NewName;
            outIsChanged = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(selected == presets.end());
        if (ImGui::Button("Rename selected") && selected != presets.end())
        {
            const std::string oldEventName = std::string(eventPrefix) + selection.Name;
            for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
            {
                for (LucianActionEventDefinition& event : (actionSettingsSet.*row.Settings).Events)
                {
                    if (event.Name == oldEventName)
                    {
                        event.Name = std::string(eventPrefix) + selection.NewName;
                    }
                }
            }
            auto node = presets.extract(selected);
            node.key() = selection.NewName;
            presets.insert(std::move(node));
            selection.Name = selection.NewName;
            outIsChanged = true;
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();

        const Iterator current = presets.find(selection.Name);
        if (current == presets.end())
        {
            ImGui::TextDisabled("Select an entry to edit, or type a name and Add.");
            return nullptr;
        }
        // 参照中の設定を消すと保存できなくなるため、使っているイベントがある間は消せない。
        const std::string eventName = std::string(eventPrefix) + current->first;
        int useCount = 0;
        for (const LucianActionTable::ActionSettingsEntry& row : kActionSettings)
        {
            const std::vector<LucianActionEventDefinition>& events = (actionSettingsSet.*row.Settings).Events;
            useCount += static_cast<int>(std::count_if(events.begin(), events.end(),
                [&eventName](const LucianActionEventDefinition& event) { return event.Name == eventName; }));
        }
        ImGui::BeginDisabled(useCount > 0);
        const bool isRemoved = ImGui::Button("Remove selected");
        ImGui::EndDisabled();
        if (useCount > 0)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("Used by %d event(s)", useCount);
        }
        if (isRemoved)
        {
            presets.erase(current);
            selection.Name.clear();
            outIsChanged = true;
            return nullptr;
        }
        ImGui::Text("Editing: %s", current->first.c_str());
        return &current->second;
    }

    // eventToEdit が kind のイベントなら、その設定の名前を返す。それ以外は空。
    std::string GetPresetToEdit(const std::string& eventToEdit, LucianActionEventKind kind)
    {
        if (GetLucianActionEventKind(eventToEdit) != kind) return {};

        return std::string(GetLucianActionEventResourceName(eventToEdit));
    }

    bool DrawCameraShots(LucianActionSettingsSet& actionSettingsSet, const std::string& eventToEdit)
    {
        const std::string shotToEdit = GetPresetToEdit(eventToEdit, LucianActionEventKind::Camera);
        if (!BeginSharedPresets("Camera shots", !shotToEdit.empty())) return false;

        ImGui::PushID("CameraShots");
        ImGui::TextWrapped("Create and preview shared camera shots here. Use a Camera: Shot event to choose when a shot plays.");
        static SharedPresetSelection s_Selection;
        bool isChanged = false;
        CameraShotSettings* selected = DrawSharedPresetList(actionSettingsSet.CameraShots, kLucianCameraEventPrefix,
            CameraShotSettings{{}, 0.15f, 0.5f, false, 0.3f}, actionSettingsSet, shotToEdit, s_Selection, isChanged);
        if (!selected)
        {
            ImGui::PopID();
            return isChanged;
        }

        CameraShotSettings& shot = *selected;
        ImGui::SeparatorText("Timing (game seconds)");
        isChanged |= Number("Blend in seconds", shot.BlendInSeconds);
        if (shot.IsHeldThroughRun)
        {
            ImGui::TextUnformatted("Hold through run");
        }
        else
        {
            isChanged |= ImGui::Checkbox("Hold until action ends", &shot.IsHeldUntilActionEnd);
            ImGui::SetItemTooltip("Keeps the shot until the action ends (e.g. the just-evade slow motion).");
            if (!shot.IsHeldUntilActionEnd)
            {
                isChanged |= Number("Hold seconds", shot.HoldSeconds);
            }
        }
        isChanged |= Number("Blend out seconds", shot.BlendOutSeconds);
        ImGui::SetItemTooltip("When the action ends or is interrupted, the rest of the hold is skipped and the blend out starts.");
        ImGui::SeparatorText("Framing");
        isChanged |= Number("Arm length offset", shot.Offset.ArmLength);
        ImGui::SetItemTooltip("Negative moves the camera closer.");
        isChanged |= Number("FOV offset (deg)", shot.Offset.FieldOfViewDegrees);
        isChanged |= Number("Yaw offset (deg)", shot.Offset.YawDegrees);
        isChanged |= Number("Pitch offset (deg)", shot.Offset.PitchDegrees);
        ImGui::SetItemTooltip("Positive raises the camera to look down.");
        ImGui::SeparatorText("Offsets (x: camera right, y: world up, z: horizontal forward)");
        isChanged |= ImGui::InputFloat3("Position offset", &shot.Offset.Position.x, "%.3f");
        ImGui::SetItemTooltip("Moves the camera; it keeps looking at the same point. Not pushed out of walls.");
        isChanged |= ImGui::InputFloat3("Look-at offset", &shot.Offset.LookAt.x, "%.3f");
        // 読み込み時の範囲に収め、下書きが保存できない値にならないようにする。
        shot.BlendInSeconds = std::max(shot.BlendInSeconds, 0.0f);
        shot.HoldSeconds = std::max(shot.HoldSeconds, 0.0f);
        shot.BlendOutSeconds = std::max(shot.BlendOutSeconds, 0.0f);
        shot.Offset.FieldOfViewDegrees = std::clamp(shot.Offset.FieldOfViewDegrees, -169.0f, 169.0f);
        shot.Offset.PitchDegrees = std::clamp(shot.Offset.PitchDegrees, -88.0f, 88.0f);
        if (ImGui::Button("Preview"))
        {
            if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
            {
                cameras->StartShot(shot);
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Plays this draft now (3D free camera only). Ending the current action ends it early.");
        ImGui::PopID();
        return isChanged;
    }

    // モーフごとの重み。0 にしたモーフは設定から外す。
    bool DrawMorphWeights(LucianExpressionSettings& settings, const std::vector<std::string>& morphNames, bool isMouth)
    {
        bool isChanged = false;
        for (const std::string& name : morphNames)
        {
            if (LucianExpression::IsMouthShape(name) != isMouth)
            {
                continue;
            }
            const auto found = settings.Weights.find(name);
            float weight = (found != settings.Weights.end()) ? found->second : 0.0f;
            if (!ImGui::SliderFloat(name.c_str(), &weight, 0.0f, LucianExpressionSettings::kMaxWeight, "%.2f", ImGuiSliderFlags_AlwaysClamp))
            {
                continue;
            }
            if (weight > 0.0f)
            {
                settings.Weights[name] = weight;
            }
            else
            {
                settings.Weights.erase(name);
            }
            isChanged = true;
        }
        return isChanged;
    }

    bool DrawExpressions(LucianActionSettingsSet& actionSettingsSet, const std::string& eventToEdit, LucianExpression& face)
    {
        const std::string expressionToEdit = GetPresetToEdit(eventToEdit, LucianActionEventKind::Expression);
        if (!BeginSharedPresets("Expressions", !expressionToEdit.empty())) return false;

        ImGui::PushID("Expressions");
        ImGui::TextWrapped("Create shared expressions here. Use an Expression event to choose when a face starts; it returns to neutral when the action ends.");
        static SharedPresetSelection s_Selection;
        bool isChanged = false;
        LucianExpressionSettings* selected = DrawSharedPresetList(actionSettingsSet.Expressions, kLucianExpressionEventPrefix,
            LucianExpressionSettings{{}, 0.1f, 0.2f}, actionSettingsSet, expressionToEdit, s_Selection, isChanged);
        if (!selected)
        {
            ImGui::PopID();
            return isChanged;
        }

        static bool s_IsPreviewEnabled = false;
        ImGui::Checkbox("Show on face", &s_IsPreviewEnabled);
        ImGui::SetItemTooltip("Holds this draft on Lucian's face while this section is open, instead of the face the action plays.");
        ImGui::SeparatorText("Timing (real seconds)");
        isChanged |= Number("Blend in seconds", selected->BlendInSeconds);
        isChanged |= Number("Blend out seconds", selected->BlendOutSeconds);
        ImGui::SetItemTooltip("Used when the action ends or is interrupted. Not slowed by the just-evade slow motion.");
        // 読み込み時の範囲に収め、下書きが保存できない値にならないようにする。
        selected->BlendInSeconds = std::max(selected->BlendInSeconds, 0.0f);
        selected->BlendOutSeconds = std::max(selected->BlendOutSeconds, 0.0f);
        ImGui::SeparatorText("Face (1 = as modeled)");
        isChanged |= DrawMorphWeights(*selected, face.GetMorphNames(), false);
        ImGui::SeparatorText("Mouth (replaces the mouth of the face above)");
        isChanged |= DrawMorphWeights(*selected, face.GetMorphNames(), true);
        if (s_IsPreviewEnabled)
        {
            face.ShowPreview(*selected);
        }
        ImGui::PopID();
        return isChanged;
    }

    // ----- Afterimage -----
    // 一覧の未保存印でも使うので、関数の外に置く。
    bool s_IsAfterimageModified = false;
    bool s_IsSwordTrailModified = false;

    bool DrawAfterimageCurve(LucianAfterimageSettings& settings)
    {
        using DirectX::SimpleMath::Vector2;
        ImGui::TextUnformatted("Y（縦軸） 移動距離");
        char distanceLabel[64]{};
        char timeLabel[64]{};
        std::snprintf(distanceLabel, sizeof(distanceLabel), "%.2f", settings.Distance);
        std::snprintf(timeLabel, sizeof(timeLabel), "%.3f 秒", settings.FlightSeconds);
        const float leftMargin = ImGui::CalcTextSize(distanceLabel).x + 12.0f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 size(std::max(leftMargin + 60.0f, ImGui::GetContentRegionAvail().x), ImGui::GetFontSize() * 10.0f);
        ImGui::InvisibleButton("##AfterimageCurve", size);
        constexpr float kPadding = 10.0f;
        const float width = size.x - leftMargin - kPadding;
        const float height = size.y - 2.0f * kPadding - ImGui::GetTextLineHeight();
        const ImVec2 start(origin.x + leftMargin, origin.y + size.y - kPadding - ImGui::GetTextLineHeight());
        const ImVec2 end(start.x + width, start.y - height);
        const auto toScreen = [&](const Vector2& point)
        {
            return ImVec2(start.x + point.x * width, start.y - point.y * height);
        };
        const ImVec2 mouse = ImGui::GetMousePos();
        const auto distanceSquared = [&](const Vector2& point)
        {
            const ImVec2 screen = toScreen(point);
            const float dx = screen.x - mouse.x;
            const float dy = screen.y - mouse.y;
            return dx * dx + dy * dy;
        };
        static int s_DraggedPoint = -1;
        if (ImGui::IsItemActivated())
        {
            const float first = distanceSquared(settings.LaunchControl);
            const float second = distanceSquared(settings.BrakeControl);
            s_DraggedPoint = -1;
            if (std::min(first, second) <= kPadding * kPadding)
            {
                s_DraggedPoint = (first <= second) ? 0 : 1;
            }
        }
        bool isChanged = false;
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f) && s_DraggedPoint >= 0)
        {
            const bool isLaunch = s_DraggedPoint == 0;
            Vector2& point = isLaunch ? settings.LaunchControl : settings.BrakeControl;
            const Vector2 low = isLaunch ? Vector2::Zero : settings.LaunchControl;
            const Vector2 high = isLaunch ? settings.BrakeControl : Vector2::One;
            const Vector2 next(std::clamp((mouse.x - start.x) / width, low.x, high.x),
                std::clamp((start.y - mouse.y) / height, low.y, high.y));
            isChanged = point != next;
            point = next;
        }
        if (ImDrawList* draw = ImGui::GetWindowDrawList())
        {
            const ImVec2 first = toScreen(settings.LaunchControl);
            const ImVec2 second = toScreen(settings.BrakeControl);
            const ImU32 grid = ImGui::GetColorU32(ImGuiCol_Border);
            const ImU32 launch = IM_COL32(245, 173, 73, 255);
            const ImU32 brake = IM_COL32(87, 190, 244, 255);
            draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), ImGui::GetColorU32(ImGuiCol_FrameBg));
            for (int tick = 0; tick <= 4; ++tick)
            {
                const float fraction = static_cast<float>(tick) / 4.0f;
                const float x = start.x + width * fraction;
                const float y = start.y - height * fraction;
                draw->AddLine(ImVec2(x, start.y), ImVec2(x, end.y), grid);
                draw->AddLine(ImVec2(start.x, y), ImVec2(end.x, y), grid);
            }
            const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
            const float halfLine = ImGui::GetTextLineHeight() * 0.5f;
            draw->AddText(ImVec2(origin.x + 2.0f, end.y - halfLine), textColor, distanceLabel);
            draw->AddText(ImVec2(start.x - ImGui::CalcTextSize("0").x - 8.0f, start.y - halfLine), textColor, "0");
            draw->AddText(ImVec2(start.x, start.y + kPadding), textColor, "0 秒");
            draw->AddText(ImVec2(end.x - ImGui::CalcTextSize(timeLabel).x, start.y + kPadding), textColor, timeLabel);
            draw->AddLine(start, first, launch);
            draw->AddLine(end, second, brake);
            draw->AddBezierCubic(start, first, second, end, ImGui::GetColorU32(ImGuiCol_Text), 2.5f, 64);
            draw->AddCircleFilled(first, 5.0f, launch);
            draw->AddCircleFilled(second, 5.0f, brake);
        }
        ImGui::TextUnformatted("X（横軸） 飛び出してからの時間（秒）");
        ImGui::TextWrapped("白い線が急なほど速く進みます。オレンジの点で出だしを、青い点で止まり方を調整します。");
        if (ImGui::TreeNode("制御点の座標（0 ～ 1）"))
        {
            // 制御点が重なったときも個別に調整できる。
            isChanged |= ImGui::SliderFloat("出だしの点 X", &settings.LaunchControl.x, 0.0f, settings.BrakeControl.x, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::SliderFloat("出だしの点 Y", &settings.LaunchControl.y, 0.0f, settings.BrakeControl.y, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::SliderFloat("終わりの点 X", &settings.BrakeControl.x, settings.LaunchControl.x, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::SliderFloat("終わりの点 Y", &settings.BrakeControl.y, settings.LaunchControl.y, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TreePop();
        }
        return isChanged;
    }

    // ----- 副次モーション -----
    bool s_IsSecondaryMotionModified = false;
    std::string s_SecondaryMotionMessage;
    LucianSkirtSettings s_SkirtDraft;
    BoneSpringSettings s_EarDraft;
    LucianRunLeanSettings s_RunLeanDraft;
    LucianDroneHoldSwaySettings s_DroneSwayDraft;
    std::uint64_t s_SecondaryMotionCharacterId = 0;

    bool DrawSpring(BoneSpringSettings& spring)
    {
        bool isChanged = ImGui::DragFloat("Stiffness", &spring.Stiffness, 1.0f, 0.01f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("アニメーションの姿勢へ戻る強さ。大きいほど硬く、揺れが速い。");
        isChanged |= ImGui::DragFloat("Damping rate (/sec)", &spring.DampingRatePerSecond, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("揺れが収まる速さ。0 は揺れ続ける。");
        isChanged |= ImGui::DragFloat("Inertia", &spring.Inertia, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("根元の速度変化を先端の揺れへ伝える割合。0 は揺れない。");
        isChanged |= ImGui::DragFloat("Max degrees", &spring.MaxDegrees, 0.5f, 0.1f, 89.9f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("アニメーションの向きから曲がれる最大角度。");
        return isChanged;
    }

    // 脚の衝突判定。骨の裙とメッシュの裙は同じ項目を別々の値で持つ。
    bool DrawLegCollision(float& thighRadius, float& calfRadius, float& legMargin)
    {
        ImGui::SeparatorText("Leg collision");
        bool isChanged = ImGui::DragFloat("Upper leg size", &thighRadius, 0.001f, 0.001f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("太ももの衝突判定の大きさ。大きくするとスカートが押し出されます。見た目の脚は変わりません。");
        isChanged |= ImGui::DragFloat("Lower leg size", &calfRadius, 0.001f, 0.001f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("ふくらはぎの衝突判定の大きさ。大きくするとスカートが押し出されます。見た目の脚は変わりません。");
        isChanged |= ImGui::DragFloat("Leg gap", &legMargin, 0.001f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("大きくすると、太ももとふくらはぎの両方からスカートが離れます。");
        return isChanged;
    }
}

// ===== 頁（Settings 窓と Action Editor が呼ぶ） =====

void ImGui_LucianSettings::DrawCombat(SceneEditor& editor, LucianCharacter* player, CombatPage page)
{
    // 四つの頁は lucian.json の同じ編集稿を共有する。どの頁の Save も四頁分をまとめて書く。
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("LucianCombat", "Player", LucianDataLoader::kCharacterPath, ImGui_SettingsBar::kOnRestart, s_IsLucianCombatModified);
    ImGui::TextDisabled("Footsteps & foot IK, Lock-on camera, Player hit & defeat and Just evade share one draft: Save writes all four.");
    if (!s_IsLucianCombatLoaded || action == ImGui_SettingsBar::Action::Reload)
    {
        LucianCharacterData loaded;
        if (LucianDataLoader::LoadCharacter(loaded, s_LucianCombatMessage))
        {
            s_LucianCombat = std::move(loaded);
            s_IsLucianCombatLoaded = true;
            s_IsLucianCombatModified = false;
            s_LucianCombatMessage.clear();
        }
    }
    if (!s_IsLucianCombatLoaded)
    {
        ImGui::TextWrapped("%s", s_LucianCombatMessage.c_str());
        return;
    }
    if (action == ImGui_SettingsBar::Action::Save)
    {
        SaveCombat(s_LucianCombatMessage);
    }
    // 主役は生成される時にだけこの値を読む。保存と作り直しを一度に行い、今の関卡ですぐ確かめる。
    if (ImGui::Button("Save and restart stage##LucianCombat") && SaveCombat(s_LucianCombatMessage))
    {
        editor.RequestStageRestart();
    }
    ImGui::SetItemTooltip("The player returns to the start position and defeated enemies come back.");
    if (!s_LucianCombatMessage.empty())
    {
        ImGui::TextWrapped("%s", s_LucianCombatMessage.c_str());
    }
    bool isChanged = false;
    LucianLockOnSettings& lock = s_LucianCombat.LockOn;
    CameraLockFramingSettings& framing = s_LucianCombat.LockFraming;
    ImGui::PushID("LucianCombat");
    if (page == CombatPage::Footsteps)
    {
        ImGui::SeparatorText("Foot contact effects");
        EventResourceNames& resources = GetEventResourceNames();
        if (ImGui::Button("Reload effect list"))
        {
            LoadEventResourceNames(resources);
        }
        if (resources.LoopingByEffect.empty() && !resources.Error.empty())
        {
            ImGui::TextWrapped("%s", resources.Error.c_str());
        }
        LucianFootContactEffectSettings& effects = s_LucianCombat.FootContactEffects;
        isChanged |= SelectFootContactEffect("Landing", effects.Landing, resources);
        isChanged |= SelectFootContactEffect("Ground dash", effects.Dash, resources);
        isChanged |= ImGui::DragFloat("Dash spacing (m)", &effects.DashSpacing, 0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("地上ダッシュ中の発射間隔です。0 は踏み切りの一回だけ発射します。");

        ImGui::SeparatorText("Foot IK");
        FootIK::Settings& foot = s_LucianCombat.FootIK;
        isChanged |= ImGui::DragFloat("Search up", &foot.SearchUp, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Contact range", &foot.ContactRange, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Sole offset", &foot.SoleOffset, 0.01f);
        isChanged |= ImGui::SliderFloat("Position weight", &foot.PositionWeight, 0.0f, 1.0f);
        isChanged |= ImGui::SliderFloat("Rotation weight", &foot.RotationWeight, 0.0f, 1.0f);
        isChanged |= ImGui::DragFloat("Max pelvis drop", &foot.MaxPelvisDrop, 0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Lowers the hips so a foot can reach a lower floor (e.g. standing on a ledge). 0 disables it.");
        isChanged |= ImGui::DragFloat("Pelvis drop rate /s", &foot.PelvisDropRatePerSecond, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How fast the hips follow the needed height. Higher is snappier; 0 follows instantly.");
    }
    else if (page == CombatPage::LockOn)
    {
        ImGui::SeparatorText("Lock-on");
        isChanged |= ImGui::DragFloat("Acquire distance", &lock.AcquireDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Release distance", &lock.ReleaseDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::SliderFloat("Switch stick dead zone", &lock.SwitchStickDeadZone, 0.01f, 0.99f);
        isChanged |= ImGui::DragFloat("Attack assist distance", &lock.AttackAssistDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("While locked on, ground A/B/C/heavy and air heavy attacks face the target instead of the stick when it is within this horizontal distance.");
        ImGui::TextDisabled("Release distance must be at least the acquire distance.");

        ImGui::SeparatorText("Camera framing");
        isChanged |= ImGui::DragFloat("Near look distance", &framing.NearLookDistance, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Far look distance", &framing.FarLookDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Minimum arm length", &framing.MinArmLength, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Maximum arm length", &framing.MaxArmLength, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Arm distance scale", &framing.ArmDistanceScale, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Arm length rate", &framing.ArmLengthSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Arm yaw rate", &framing.ArmYawSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Arm yaw boost start (deg)", &framing.ArmYawBoostStartDegrees, 1.0f, 0.0f, 179.9f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Horizontal angle error above which the lock-on camera starts orbiting faster.");
        isChanged |= ImGui::DragFloat("Arm yaw boost rate", &framing.ArmYawBoostRatePerSecond, 0.1f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Extra orbit rate at 180 degrees of error. Set to zero to disable the boost.");
        isChanged |= ImGui::SliderFloat("Arm pitch (deg)", &framing.ArmPitchDegrees, -88.0f, 88.0f, "%.1f");
        ImGui::SetItemTooltip("Camera elevation the lock-on eases toward. Positive looks down. Also limited by the camera's min/max pitch.");
        isChanged |= ImGui::DragFloat("Arm pitch height scale", &framing.ArmPitchHeightScale, 0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How much of the angle up to the enemy is taken off the pitch. 0 ignores height, 1 looks up at the full angle.");
        isChanged |= ImGui::DragFloat("Arm pitch rate", &framing.ArmPitchSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Lock look rate", &framing.LockLookSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Lock look recenter rate", &framing.LockLookRecenterRatePerSecond, 0.1f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Extra horizontal tracking when both characters are on the same side. Set to zero to disable it.");
        isChanged |= ImGui::DragFloat("Unlock look rate", &framing.UnlockLookSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextDisabled("Far look distance must exceed near; maximum arm length must be at least minimum.");

        ImGui::SeparatorText("Looking up (not locked on)");
        isChanged |= ImGui::Checkbox("Move camera toward drone", &s_LucianCombat.Drone.IsAimCameraFollowEnabled);
        ImGui::SetItemTooltip("While looking up, shifts the camera toward the drone so the player's body does not block the view. Off keeps it centered on the player. Applies immediately.");
    }
    else if (page == CombatPage::HitInvincibility)
    {
        isChanged |= ImGui::DragFloat("Invincible time (sec)", &s_LucianCombat.HitInvincibleSeconds, 0.01f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("After a medium or heavy hit. Applies immediately.");
    }
    else
    {
        isChanged |= ImGui::DragFloat("Detection radius scale", &s_LucianCombat.JustEvade.RadiusScale, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Slow time scale", &s_LucianCombat.JustEvade.SlowTimeScale, 0.01f, 0.01f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Slow duration (sec)", &s_LucianCombat.JustEvade.SlowSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Message duration (sec)", &s_LucianCombat.JustEvade.MessageSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    ImGui::PopID();
    if (player)
    {
        // 再読み込みや主役の作り直しの後も編集稿と揃うよう、変更時だけでなく毎回渡す。
        player->SetHitInvincibleSeconds(s_LucianCombat.HitInvincibleSeconds);
        player->SetDroneAimCameraFollowEnabled(s_LucianCombat.Drone.IsAimCameraFollowEnabled);
    }
    if (isChanged)
    {
        s_IsLucianCombatModified = true;
        s_LucianCombatMessage.clear();
    }
}

// Appearance の頁。主役がいなくても設定ファイルから読んで編集できる。
void ImGui_LucianSettings::DrawAppearance(SceneEditor& editor)
{
    if (ImGui::Button("Edit player / sword / drone outlines"))
    {
        ImGui_GameSettings::FocusOutline(SceneObjectType::Lucian);
    }
    ImGui::SetItemTooltip("Outlines are shared per object type; opens them in Settings (Object outlines).");
    ImGui::SeparatorText("Character look");
    static std::string s_Message;
    static bool s_IsLoadTried = false;
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("LucianEffects", "Player", RenderingSettingsLoader::kPath, ImGui_SettingsBar::kLive, editor.IsLucianModified());
    // 主役がいない間は中性値のまま保存しないよう、先に設定ファイルから読む。
    if (action == ImGui_SettingsBar::Action::Reload || (!editor.IsLucianLoaded() && !s_IsLoadTried))
    {
        s_IsLoadTried = true;
        std::string error;
        if (editor.ReloadLucianSettings(error))
        {
            s_Message = (action == ImGui_SettingsBar::Action::Reload) ? "Reloaded Lucian look." : "";
        }
        else
        {
            s_Message = error;
        }
    }
    if (action == ImGui_SettingsBar::Action::Save && editor.IsLucianLoaded() && editor.SaveLucianSettings(s_Message))
    {
        s_Message = "Saved Lucian look.";
    }
    if (!s_Message.empty())
    {
        ImGui::TextWrapped("%s", s_Message.c_str());
    }
    if (editor.IsLucianLoaded())
    {
        LucianRenderingSettings settings = editor.GetLucianSettings();
        if (ImGui_LucianRenderingSettings::Draw(settings))
        {
            editor.SetLucianSettings(settings);
        }
    }
}

void ImGui_LucianSettings::DrawDrone(SceneEditor& editor)
{
    DrawDroneBulletCamera(editor);
}

void ImGui_LucianSettings::DrawActions(LucianSettingsEditor& editor, LucianCharacter& character)
{
    editor.Initialize(character);
    ImGui::PushID("Actions");
    FileControls(editor, character, true);
    ImGui::BeginChild("Action settings", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::SeparatorText("Selected action");
    static int s_SelectedActionIndex = 0;
    if (ImGui::BeginCombo("Action", kActionSettings[s_SelectedActionIndex].Name))
    {
        for (int index = 0; index < static_cast<int>(std::size(kActionSettings)); ++index)
        {
            if ((editor.ActionSettings.*kActionSettings[index].Settings).Phases.empty()) continue;
            if (ImGui::Selectable(kActionSettings[index].Name, index == s_SelectedActionIndex))
            {
                s_SelectedActionIndex = index;
            }
        }
        ImGui::EndCombo();
    }
    LucianActionSettings& actionSettings = editor.ActionSettings.*kActionSettings[s_SelectedActionIndex].Settings;
    const FieldUsage usage = GetFieldUsage(editor.ActionSettings, actionSettings);
    const bool isAttack = usage.IsAttack;
    bool isChanged = DrawPhases(actionSettings, usage);
    if (&actionSettings == &editor.ActionSettings.JustEvadeAttack &&
        ImGui::CollapsingHeader("Counterattack lift", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LucianJustEvadeAttackSettings& lift = editor.ActionSettings.JustEvadeAttackLift;
        const float durationSeconds = actionSettings.Phases.front().DurationSeconds;
        isChanged |= Number("Radius", lift.Radius);
        isChanged |= Number("Vertical range", lift.VerticalRange);
        isChanged |= Number("Rise height", lift.RiseHeight);
        isChanged |= Number("Rise seconds", lift.RiseSeconds);
        ImGui::SetItemTooltip("主役と敵が、設定した高さまで上がる時間です。");
        isChanged |= Number("Invisible seconds", lift.InvisibleSeconds);
        ImGui::SetItemTooltip("反撃の開始から、主役が姿を消して斬る演出が終わるまでの時間です。");
        isChanged |= Number("Enemy fall time (s)", lift.EnemyFallSeconds);
        ImGui::SetItemTooltip("反撃の開始から、敵が落ち始めるまでの時間です。主役は反撃が終わると落ち始めます。");
        ImGui::Text("上昇完了 %.2f 秒  /  主役の落下 %.2f 秒  /  敵の落下 %.2f 秒",
            lift.RiseSeconds, durationSeconds, lift.EnemyFallSeconds);

        std::optional<float> lastHitboxOffSeconds;
        bool isHitboxAfterEnemyFall = false;
        bool isHitboxAfterActionEnd = false;
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            const LucianActionEventKind kind = GetLucianActionEventKind(event.Name);
            if ((kind != LucianActionEventKind::HitboxOn && kind != LucianActionEventKind::HitboxOff) ||
                event.TimeBasis == LucianEventTime::ClipRatio)
            {
                continue;
            }
            const float seconds = (event.TimeBasis == LucianEventTime::PhaseSeconds) ? event.Time : event.Time * durationSeconds;
            if (kind == LucianActionEventKind::HitboxOff)
            {
                lastHitboxOffSeconds = std::max(lastHitboxOffSeconds.value_or(0.0f), seconds);
            }
            isHitboxAfterEnemyFall |= kind == LucianActionEventKind::HitboxOn && seconds > lift.EnemyFallSeconds;
            isHitboxAfterActionEnd |= seconds > durationSeconds;
        }
        if (lastHitboxOffSeconds)
        {
            ImGui::Text("最後の攻撃判定終了 %.2f 秒", *lastHitboxOffSeconds);
        }
        if (isHitboxAfterActionEnd)
        {
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "反撃の長さを超える攻撃判定イベントがあります。Events で時刻を確認してください。");
        }
        if (isHitboxAfterEnemyFall)
        {
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "敵が落ち始めた後にも攻撃判定が開きます。後半の攻撃が外れる場合があります。");
        }
    }
    if (&actionSettings == &editor.ActionSettings.AirJustEvadeAttack &&
        ImGui::CollapsingHeader("Air counterattack pull", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LucianAirCounterPullSettings& pull = editor.ActionSettings.AirCounterPull;
        isChanged |= Number("Radius", pull.Radius);
        isChanged |= Number("Pull distance", pull.Distance);
        isChanged |= Number("Stop distance", pull.StopDistance);
        isChanged |= Number("Pull seconds", pull.Seconds);
    }
    if (&actionSettings == &editor.ActionSettings.JustEvadeWarp &&
        ImGui::CollapsingHeader("Warp to enemy", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LucianJustEvadeWarpSettings& warp = editor.ActionSettings.JustEvadeWarpMove;
        isChanged |= Number("Max distance", warp.MaxDistance);
        isChanged |= Number("Stop distance", warp.StopDistance);
        ImGui::SetItemTooltip("Measured from the surface of the enemy body. Move time is the phase duration.");
    }
    if ((&actionSettings == &editor.ActionSettings.LaunchAttack || &actionSettings == &editor.ActionSettings.LaunchRiseAttack) &&
        ImGui::CollapsingHeader("Launch", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LucianLaunchSettings& launch = editor.ActionSettings.Launch;
        isChanged |= Number("Rise height", launch.RiseHeight);
        isChanged |= Number("Rise seconds", launch.RiseSeconds);
        isChanged |= Number("Enemy hold seconds", launch.EnemyHoldSeconds);
        ImGui::SetItemTooltip("敵が上がり切ってから落ち始めるまでの時間です。主役は LaunchRiseAttack の Main が終わるまで留まります。");
    }
    if (ImGui::CollapsingHeader("Movement and input"))
    {
        ImGui::TextDisabled("Grayed-out fields are not read by this action.");
        isChanged |= NumberIf(usage.IsGaitAccelerationUsed, "Start Speed", actionSettings.StartSpeed);
        isChanged |= NumberIf(usage.IsMaxSpeedUsed, usage.IsAirDroneBeam ? "Recoil speed" : "Max Speed", actionSettings.MaxSpeed);
        isChanged |= NumberIf(usage.IsGaitAccelerationUsed, "Acceleration", actionSettings.Acceleration);
        isChanged |= NumberIf(usage.IsGaitAccelerationUsed || usage.IsAirDroneBeam, "Deceleration", actionSettings.Deceleration);
        isChanged |= NumberIf(usage.IsTurnRateUsed, "Turn Degrees Per Second", actionSettings.TurnDegreesPerSecond);
        isChanged |= NumberIf(usage.IsGroundTurnUsed, "Minimum Turn Speed Scale", actionSettings.MinimumTurnSpeedScale);
        isChanged |= NumberIf(usage.IsDashCurveUsed, "Acceleration Seconds", actionSettings.AccelerationSeconds);
        isChanged |= NumberIf(usage.IsDashCurveUsed || usage.IsAirAttack || usage.IsAirDroneBeam, "Deceleration Seconds", actionSettings.DecelerationSeconds);
        if (usage.IsAirAttack)
        {
            ImGui::SetItemTooltip("空中攻撃を始めてから、水平の慣性が 0 になるまでの秒数です。0 はその場で止まります。");
        }
        isChanged |= NumberIf(usage.IsDashCurveUsed, "Plant Seconds", actionSettings.PlantSeconds);
        isChanged |= NumberIf(usage.IsDashCurveUsed, "Min Duration Seconds", actionSettings.MinDurationSeconds);
        if (usage.IsDashCurveUsed)
        {
            ImGui::SetItemTooltip("Shortest dash, and the only invincible part (also the Just Evade window). "
                "Holding the dash button and a direction extends the dash up to the phase duration; the extension is not invincible.");
        }
        isChanged |= NumberIf(usage.IsDashCurveUsed, "Dash Attack Distance", actionSettings.DashAttackDistance);
        if (usage.IsDashCurveUsed)
        {
            ImGui::SetItemTooltip("Ground dash only. Attacking during this dash plays AttackA but lunges this far over the whole swing, "
                "starting from the dash's speed and easing to a stop (from a backward dash it settles, then pushes forward). "
                "0 = a normal AttackA. Air dashes use the normal air attack.");
        }
        isChanged |= NumberIf(usage.IsTimeoutUsed, "Timeout Seconds", actionSettings.TimeoutSeconds);
        isChanged |= NumberIf(usage.IsDirectionMemoryUsed, "Direction Memory Seconds", actionSettings.DirectionMemorySeconds);
        isChanged |= NumberIf(usage.IsRootMotionDelayUsed, "Root Motion Delay Seconds", actionSettings.RootMotionDelaySeconds);
        if (usage.IsRootMotionDelayUsed)
        {
            ImGui::SetItemTooltip("RunToStop only: the body's movement trails the pose by this many seconds, so the pose settles first and the body slides a little before stopping. "
                "Keep Duration at least the time to reach Hold plus this delay, or the slide is cut off.");
        }
        isChanged |= NumberIf(usage.IsDirectionDotUsed, "Direction Dot", actionSettings.DirectionDot);
        isChanged |= NumberIf(usage.IsTurnSecondsUsed, "Turn Seconds", actionSettings.TurnSeconds);
        isChanged |= NumberIf(usage.IsJumpVelocityUsed, "Jump Velocity", actionSettings.JumpVelocity);
        isChanged |= NumberIf(usage.IsJumpGraceUsed, "Jump Grace Seconds", actionSettings.JumpGraceSeconds);
    }
    if (ImGui::CollapsingHeader("Attack and hitbox"))
    {
        ImGui::BeginDisabled(!usage.IsAttack || usage.SharedAttackName);
        const char* hitboxRadiusLabel = usage.IsGroundSpin ? "Area hitbox radius" : "Blade hitbox radius";
        isChanged |= Number(hitboxRadiusLabel, actionSettings.AttackHitboxRadius);
        isChanged |= DrawAttack(actionSettings.Attack);
        ImGui::EndDisabled();
        if (!usage.IsAttack)
        {
            ImGui::TextDisabled("Only attack actions use the hitbox and attack settings.");
        }
        if (usage.SharedAttackName)
        {
            ImGui::TextDisabled("Shared with %s. Edit them there.", usage.SharedAttackName);
        }
    }
    if (ImGui::CollapsingHeader("Charge levels"))
    {
        ImGui::BeginDisabled(!usage.IsChargeUsed);
        int remove = -1;
        for (std::size_t index = 0; index < actionSettings.ChargeLevels.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= Number("Minimum held seconds", actionSettings.ChargeLevels[index].MinSeconds);
            isChanged |= DrawAttack(actionSettings.ChargeLevels[index].Attack);
            LucianChargeLevelSettings& level = actionSettings.ChargeLevels[index];
            ImGui::TextDisabled("Rush on release (iai): slide in the charge pose to the target, invincible, then swing");
            isChanged |= Number("Rush speed", level.RushSpeed);
            ImGui::SetItemTooltip("Units per second while sliding toward the locked-on or aimed enemy. 0 = no rush, swing in place.");
            isChanged |= Number("Rush max distance", level.RushMaxDistance);
            ImGui::SetItemTooltip("Furthest the rush goes. With no enemy it slides this far straight ahead.");
            isChanged |= Number("Rush stop distance", level.RushStopDistance);
            ImGui::SetItemTooltip("Start the swing once the enemy is this close. Already closer on release = swing right away.");
            isChanged |= Text("Rush effect", level.RushEffect);
            ImGui::SetItemTooltip("Looping effect from particles.json shown during the rush (airflow trail). Empty = none.");
            if (ImGui::Button("Remove level"))
            {
                remove = static_cast<int>(index);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0)
        {
            actionSettings.ChargeLevels.erase(actionSettings.ChargeLevels.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add charge level"))
        {
            actionSettings.ChargeLevels.push_back({0.0f, actionSettings.Attack});
            isChanged = true;
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("Only Hold phases use charge levels. Minimum times must be positive and increasing.");
    }
    std::string eventToEdit;
    isChanged |= DrawEvents(actionSettings, isAttack, editor.ActionSettings, eventToEdit);
    if (ImGui::CollapsingHeader("Action transitions"))
    {
        ImGui::PushID("Transitions");
        if (IsExclusiveActionSettings(editor.ActionSettings, actionSettings))
        {
            isChanged |= DrawTransitions(actionSettings.Transitions, &actionSettings);
        }
        else
        {
            ImGui::TextDisabled("This action does not decide its own end; see Free transitions in the shared settings below.");
        }
        ImGui::PopID();
    }

    ImGui::SeparatorText("Shared across all actions");
    ImGui::TextWrapped("These settings are shared across all actions, regardless of the action selected above.");
    if (ImGui::CollapsingHeader("Free transitions (idle, move, air, landing)"))
    {
        ImGui::PushID("FreeTransitions");
        isChanged |= DrawTransitions(editor.ActionSettings.FreeTransitions, nullptr);
        ImGui::PopID();
    }
    isChanged |= DrawCameraShots(editor.ActionSettings, eventToEdit);
    isChanged |= DrawExpressions(editor.ActionSettings, eventToEdit, character.GetExpression());
    if (isChanged)
    {
        editor.IsActionSettingsModified = true;
        editor.Message.clear();
    }
    if (!editor.ActionSettings.IsValid())
    {
        ImGui::TextWrapped("Draft has invalid values or incompatible phase rules. Correct these before applying.");
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void ImGui_LucianSettings::DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character)
{
    editor.Initialize(character);
    ImGui::PushID("Animations");
    FileControls(editor, character, false);
    ImGui::BeginChild("Animation settings", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    static LucianAnimationState s_SelectedAnimation = LucianAnimationState::Idle;
    SelectAnimation("Animation", s_SelectedAnimation);
    ImGui::SeparatorText("Preview");
    ImGui::TextWrapped("Playback speed and clip range belong to Actions. Preview uses the last applied settings.");
    ImGui::BeginDisabled(!character.IsAlive() || editor.IsPending());
    if (ImGui::Button("Play preview"))
    {
        character.StartAnimationPreview(s_SelectedAnimation);
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop preview"))
    {
        character.StopAnimationPreview();
    }
    LucianAnimationController& controller = character.GetAnimationController();
    ImGui::BeginDisabled(!controller.IsPreviewing());
    float time = controller.GetClipRatio();
    if (ImGui::SliderFloat("Preview clip ratio", &time, 0.0f, 1.0f, "%.4f"))
    {
        controller.SeekPreview(time);
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::SeparatorText("Animation settings");
    LucianAnimationDefinition& animationDefinition = editor.AnimationDefinitions.*kAnimations[static_cast<std::size_t>(s_SelectedAnimation)].Definition;
    bool isChanged = Text("Animation file", animationDefinition.AnimationFile);
    ImGui::TextDisabled("Relative to assets/model/DrHeart_Lucian_SF/Anim/");
    isChanged |= Text("Mirror animation file", animationDefinition.MirrorAnimationFile);
    ImGui::SetItemTooltip("Optional left/right mirrored copy of the clip. Used by RunToStop: the version whose front foot "
        "matches the pose when stopping is played. Empty = no mirror.");
    isChanged |= ImGui::Checkbox("Loop", &animationDefinition.IsLooping);
    isChanged |= ImGui::Checkbox("Clip Foot IK enabled", &animationDefinition.IsFootIKEnabled);
    isChanged |= Number("Clip Foot IK min contact range", animationDefinition.FootIKMinContactRange);
    isChanged |= Number("Model yaw offset (degrees)", animationDefinition.ModelYawOffsetDegrees);
    if (isChanged)
    {
        editor.IsAnimationDefinitionsModified = true;
        editor.Message.clear();
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void ImGui_LucianSettings::DrawAfterimage(LucianCharacter& character)
{
    LucianAfterimages* afterimages = character.GetAfterimages();
    if (!afterimages) return;
    static std::uint64_t s_CharacterId = 0;
    bool& s_IsModified = s_IsAfterimageModified;
    static LucianAfterimageSettings s_Draft{};
    static std::string s_Message;
    if (s_CharacterId != character.GetId())
    {
        s_CharacterId = character.GetId();
        if (s_IsModified)
        {
            afterimages->SetPlaybackSettings(s_Draft);
        }
    }
    LucianAfterimageSettings settings = afterimages->GetSettings();
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Afterimage", "Player", LucianDataLoader::kCharacterPath, ImGui_SettingsBar::kLive, s_IsModified);
    if (action == ImGui_SettingsBar::Action::Save && LucianDataLoader::SaveAfterimagePlayback(settings, s_Message))
    {
        s_IsModified = false;
        s_Message = "Saved afterimage playback.";
    }
    if (action == ImGui_SettingsBar::Action::Reload)
    {
        LucianCharacterData data;
        if (LucianDataLoader::LoadCharacter(data, s_Message))
        {
            afterimages->SetPlaybackSettings(data.Afterimage);
            settings = afterimages->GetSettings();
            s_IsModified = false;
            s_Message = "Reloaded afterimage playback.";
        }
    }
    if (!s_Message.empty())
    {
        ImGui::TextWrapped("%s", s_Message.c_str());
    }
    ImGui::BeginChild("Afterimage settings", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextWrapped("分身は飛び出したあと、その場で止まり、最後に消えます。");
    bool isChanged = ImGui::DragFloat("飛び出す距離", &settings.Distance, 0.01f, 0.001f, FLT_MAX, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("主役から各分身の停止位置までの距離です。Ctrl + クリックで直接入力できます。");
    if (ImGui::BeginTable("Afterimage timing", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("動き");
        ImGui::TableSetupColumn("長さ（秒）");
        ImGui::TableSetupColumn("開始 ～ 終了");
        ImGui::TableHeadersRow();
        double elapsed = 0.0;
        const auto drawPhase = [&](const char* label, float& seconds, float minimum)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableNextColumn();
            ImGui::PushID(label);
            ImGui::SetNextItemWidth(-FLT_MIN);
            isChanged |= ImGui::DragFloat("##seconds", &seconds, 0.01f, minimum, FLT_MAX, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("左右にドラッグして変更。Ctrl + クリックで秒数を入力できます。");
            ImGui::PopID();
            ImGui::TableNextColumn();
            ImGui::Text("%.3f ～ %.3f 秒", elapsed, elapsed + seconds);
            elapsed += seconds;
        };
        drawPhase("飛び出す", settings.FlightSeconds, 0.001f);
        drawPhase("その場で止まる", settings.HoldSeconds, 0.0f);
        drawPhase("消えていく", settings.FadeSeconds, 0.0f);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("ゲーム時間で指定します。スロー中は残像もゆっくり動きます。");
    if (ImGui::CollapsingHeader("詳細：飛び出す速さのカーブ"))
    {
        isChanged |= DrawAfterimageCurve(settings);
    }
    if (isChanged)
    {
        afterimages->SetPlaybackSettings(settings);
        s_Draft = settings;
        s_IsModified = true;
        s_Message.clear();
    }
    ImGui::EndChild();
}

void ImGui_LucianSettings::DrawSwordTrail(LucianCharacter& character)
{
    const std::shared_ptr<LucianSwordTrail> trail = character.GetSwordTrail();
    if (!trail || !trail->IsActive())
    {
        ImGui::TextDisabled("Sword trail is unavailable.");
        return;
    }

    static std::uint64_t s_TrailId = 0;
    static LucianSwordTrailStyleSet s_Draft;
    static std::string s_Message;
    if (s_TrailId != trail->GetId())
    {
        s_TrailId = trail->GetId();
        if (s_IsSwordTrailModified)
        {
            trail->SetRefractionSettings(s_Draft);
        }
    }

    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw(
        "Sword Trail", "Player", LucianSwordTrailLoader::kPath, ImGui_SettingsBar::kLive, s_IsSwordTrailModified);
    if (action == ImGui_SettingsBar::Action::Save && s_IsSwordTrailModified)
    {
        if (LucianSwordTrailLoader::SaveRefraction(trail->GetStyles(), s_Message))
        {
            s_IsSwordTrailModified = false;
            s_Message = "Saved sword trail refraction.";
        }
    }
    if (action == ImGui_SettingsBar::Action::Reload)
    {
        LucianSwordTrailStyleSet saved;
        if (LucianSwordTrailLoader::Load(saved, s_Message))
        {
            trail->SetRefractionSettings(saved);
            s_IsSwordTrailModified = false;
            s_Message = "Reloaded sword trail refraction.";
        }
    }
    ImGui::TextDisabled("Changes apply immediately. Swing the sword to preview.");
    if (!s_Message.empty())
    {
        ImGui::TextWrapped("%s", s_Message.c_str());
    }

    ImGui::BeginChild("Sword trail settings", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    LucianSwordTrailStyleSet styles = trail->GetStyles();
    bool isChanged = false;
    for (LucianSwordTrailSettings& style : styles.Styles)
    {
        ImGui::PushID(style.Name.c_str());
        ImGui::SeparatorText(style.Name.c_str());
        isChanged |= ImGui::DragFloat("Distortion (pixels)", &style.DistortionPixels,
            0.25f, 0.0f, FLT_MAX, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Maximum rightward sampling offset in screen pixels. Fades to zero at the trail edges.");
        isChanged |= ImGui::DragFloat("Brightness gain", &style.BrightnessGain,
            0.01f, 0.0f, FLT_MAX, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("0.25 increases the sampled HDR color by 25%% before blending.");
        isChanged |= ImGui::DragFloat("Added light", &style.AddedLight,
            0.01f, 0.0f, FLT_MAX, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("White light added regardless of the background. Raise it if the trail is hard to see in dark places.");
        if (!std::isfinite(style.DistortionPixels) || !std::isfinite(style.BrightnessGain) || !std::isfinite(style.AddedLight))
        {
            ImGui::PopID();
            ImGui::EndChild();
            s_Message = "Refraction values must be finite.";
            return;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (isChanged)
    {
        trail->SetRefractionSettings(styles);
        s_Draft = styles;
        s_IsSwordTrailModified = true;
        s_Message.clear();
    }
}

void ImGui_LucianSettings::DrawSecondaryMotion(LucianCharacter& character)
{
    ImGui::PushID("Secondary Motion");
    if (s_SecondaryMotionCharacterId != character.GetId())
    {
        s_SecondaryMotionCharacterId = character.GetId();
        if (s_IsSecondaryMotionModified)
        {
            character.SetSkirtSettings(s_SkirtDraft);
            character.SetEarSpringSettings(s_EarDraft);
            character.SetRunLeanSettings(s_RunLeanDraft);
            character.SetDroneHoldSwaySettings(s_DroneSwayDraft);
        }
    }
    LucianSkirtSettings skirt = character.GetSkirtSettings();
    BoneSpringSettings ear = character.GetEarSpringSettings();
    LucianRunLeanSettings runLean = character.GetRunLeanSettings();
    LucianDroneHoldSwaySettings droneSway = character.GetDroneHoldSwaySettings();
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Secondary Motion", "Player", "assets/settings/lucian.json", ImGui_SettingsBar::kLive, s_IsSecondaryMotionModified);
    if (action == ImGui_SettingsBar::Action::Save &&
        LucianDataLoader::SaveSecondaryMotionSettings(skirt, ear, runLean, droneSway, s_SecondaryMotionMessage))
    {
        s_IsSecondaryMotionModified = false;
        s_SecondaryMotionMessage = "Saved secondary motion settings.";
    }
    bool isChanged = false;
    if (action == ImGui_SettingsBar::Action::Reload)
    {
        LucianCharacterData data;
        if (LucianDataLoader::LoadCharacter(data, s_SecondaryMotionMessage))
        {
            skirt = data.Skirt;
            ear = data.EarSpring;
            runLean = data.RunLean;
            droneSway = data.DroneHoldSway;
            isChanged = true;
            s_SecondaryMotionMessage = "Reloaded secondary motion settings.";
        }
    }
    ImGui::TextDisabled("Changes apply immediately.");
    if (!s_SecondaryMotionMessage.empty())
    {
        ImGui::TextWrapped("%s", s_SecondaryMotionMessage.c_str());
    }
    ImGui::Separator();
    ImGui::BeginChild("Secondary Motion settings", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::SeparatorText("Run Lean");
    bool isRunLeanEdited = ImGui::DragFloat("Max angle (deg)", &runLean.MaxDegrees, 0.1f, 0.0f, 89.9f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("走行中に傾ける最大角度。0 で無効。");
    isRunLeanEdited |= ImGui::SliderFloat("Hip share", &runLean.HipsShare, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("傾きのうち腰で受け持つ割合。残りは背骨で加える。");
    isRunLeanEdited |= ImGui::DragFloat("Lean rate (/sec)", &runLean.LeanRatePerSecond, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    isRunLeanEdited |= ImGui::DragFloat("Return rate (/sec)", &runLean.ReturnRatePerSecond, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    isRunLeanEdited |= ImGui::DragFloat("Min speed", &runLean.MinSpeed, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    isRunLeanEdited |= ImGui::DragFloat("Turn dead zone (deg/sec)", &runLean.TurnDeadZoneDegreesPerSecond, 0.5f, 0.0f, 3600.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    isRunLeanEdited |= ImGui::DragFloat("Degrees per lateral acceleration", &runLean.DegreesPerLateralAcceleration, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

    bool isEdited = false;
    ImGui::SeparatorText("Drone");
    bool isDroneHover = character.IsDroneHoverEnabled();
    if (ImGui::Checkbox("Drone bobs up and down when idle", &isDroneHover))
    {
        character.SetDroneHoverEnabled(isDroneHover);
    }
    ImGui_Tooltip::Show("待機中の無人機をゆっくり上下に揺らします。連射中は自動で揺れが止まります。\n"
        "このチェックは試験用で、保存されません。揺れ幅と周期は lucian.json の hoverAmplitude と hoverFrequency で調整します。");
    ImGui::SeparatorText("Drone hang sway");
    ImGui::TextDisabled("How the body swings while hanging from the drone.");
    // 範囲は LucianDataLoader の検証と同じ（maxDegrees < 90、ratePerSecond > 0）。
    bool isDroneSwayEdited = ImGui::DragFloat("Max angle (deg)##DroneSway", &droneSway.MaxDegrees, 0.1f, 0.0f, 89.9f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("体が振れる最大の角度。0 で揺れない。");
    isDroneSwayEdited |= ImGui::DragFloat("Degrees per speed", &droneSway.DegreesPerSpeed, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("水平の速さが変わった分を何度の振れにするか。大きいほど大きく振れる。");
    isDroneSwayEdited |= ImGui::DragFloat("Return rate (/sec)##DroneSway", &droneSway.RatePerSecond, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("振れが元へ戻る速さ。大きいほど早く収まる。");
    ImGui::SeparatorText("Ear spring");
    ImGui::PushID("Ear");
    isEdited |= DrawSpring(ear);
    ImGui::PopID();

    // 表示に使う方式は玩家の選択。もう一方も編集できるが、切り替えるまで見た目は変わらない。
    const bool isBoneSpring = character.IsSkirtBoneSpringEnabled();
    ImGui::SeparatorText("Skirt");
    ImGui::TextWrapped("Active: %s. Switch in the pause menu (Skirt motion).", (isBoneSpring) ? "Bone spring" : "Mesh cloth");
    if (ImGui::TreeNodeEx((isBoneSpring) ? "Bone skirt (active)###BoneSpring" : "Bone skirt (inactive)###BoneSpring", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextDisabled("These settings affect the bone skirt only.");
        isEdited |= DrawLegCollision(skirt.SpringThighRadius, skirt.SpringCalfRadius, skirt.SpringLegMargin);
        ImGui::SeparatorText("Motion");
        isEdited |= DrawSpring(skirt.Spring);
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx((isBoneSpring) ? "Mesh skirt (inactive)###Cloth" : "Mesh skirt (active)###Cloth", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextDisabled("These settings affect the mesh skirt only.");
        isEdited |= DrawLegCollision(skirt.ThighRadius, skirt.CalfRadius, skirt.LegMargin);
        ImGui::SeparatorText("Motion");
        SkirtClothSettings& cloth = skirt.Cloth;
        isEdited |= ImGui::DragFloat("Follow strength", &cloth.FollowStrength, 0.5f, 0.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("アニメーションの位置へ引き戻す強さ。");
        isEdited |= ImGui::DragFloat("Damping", &cloth.Damping, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isEdited |= ImGui::DragFloat("Gravity", &cloth.Gravity, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isEdited |= ImGui::SliderFloat("Edge stiffness", &cloth.EdgeStiffness, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("辺の長さを戻す割合。0 は戻さない、1 は一回で全量。");
        isEdited |= ImGui::DragFloat("Max displacement", &cloth.MaxDisplacement, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("アニメーション位置からの最大変位。");
        isEdited |= ImGui::DragFloat("Max speed", &cloth.MaxSpeed, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isEdited |= ImGui::DragFloat("Reset distance", &cloth.ResetDistance, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("目標位置がこれ以上跳んだら慣性を捨てて目標へ戻す。");
        ImGui::TreePop();
    }
    ImGui::EndChild();
    if (isEdited || isRunLeanEdited || isDroneSwayEdited)
    {
        s_IsSecondaryMotionModified = true;
        s_SkirtDraft = skirt;
        s_EarDraft = ear;
        s_RunLeanDraft = runLean;
        s_DroneSwayDraft = droneSway;
        s_SecondaryMotionMessage.clear();
    }
    if (isDroneSwayEdited || isChanged)
    {
        character.SetDroneHoldSwaySettings(droneSway);
    }
    if (isEdited || isChanged)
    {
        character.SetSkirtSettings(skirt);
        character.SetEarSpringSettings(ear);
    }
    if (isRunLeanEdited || isChanged)
    {
        character.SetRunLeanSettings(runLean);
    }
    if (action == ImGui_SettingsBar::Action::Reload && isChanged)
    {
        s_IsSecondaryMotionModified = false;
    }
    ImGui::PopID();
}

// ===== 未保存の問い合わせと頁の要求 =====

bool ImGui_LucianSettings::IsCombatModified()
{
    return s_IsLucianCombatModified;
}

bool ImGui_LucianSettings::IsAfterimageModified() { return s_IsAfterimageModified; }

bool ImGui_LucianSettings::IsSwordTrailModified() { return s_IsSwordTrailModified; }

bool ImGui_LucianSettings::IsSecondaryMotionModified() { return s_IsSecondaryMotionModified; }

bool ImGui_LucianSettings::SaveAfterimage(LucianCharacter& character, std::string& message)
{
    LucianAfterimages* afterimages = character.GetAfterimages();
    if (!afterimages || !LucianDataLoader::SaveAfterimagePlayback(afterimages->GetSettings(), message)) return false;

    s_IsAfterimageModified = false;
    return true;
}

bool ImGui_LucianSettings::SaveSwordTrail(LucianCharacter& character, std::string& message)
{
    const std::shared_ptr<LucianSwordTrail> trail = character.GetSwordTrail();
    if (!trail || !LucianSwordTrailLoader::SaveRefraction(trail->GetStyles(), message)) return false;

    s_IsSwordTrailModified = false;
    return true;
}

bool ImGui_LucianSettings::SaveSecondaryMotion(LucianCharacter& character, std::string& message)
{
    if (!LucianDataLoader::SaveSecondaryMotionSettings(character.GetSkirtSettings(), character.GetEarSpringSettings(),
        character.GetRunLeanSettings(), character.GetDroneHoldSwaySettings(), message)) return false;

    s_IsSecondaryMotionModified = false;
    return true;
}

bool ImGui_LucianSettings::SaveCombat(std::string& message)
{
    if (!LucianDataLoader::SaveCombatSettings(s_LucianCombat, message)) return false;

    s_IsLucianCombatModified = false;
    s_LucianCombatMessage = "Saved. Restart the stage to apply.";
    return true;
}
