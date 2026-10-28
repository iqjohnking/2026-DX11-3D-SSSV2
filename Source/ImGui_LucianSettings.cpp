#include "ImGui_LucianSettings.h"

#include <algorithm>
#include <array>
#include <imgui.h>
#include "LucianSettingsEditor.h"
#include "LucianCharacter.h"

namespace
{
    constexpr const char* kPhaseNames[] = {"Main", "Recovery", "Rise", "Hover", "Fall", "Landing", "Charge"};
    constexpr const char* kEndNames[] = {"Animation", "Time", "Grounded", "Input", "TimeAndHold", "Hold"};
    using ActionMember = LucianActionSettings LucianActionSettingsSet::*;
    constexpr std::pair<const char*, ActionMember> kActions[] = {
        {"Idle", &LucianActionSettingsSet::Idle},
        {"CombatIdle", &LucianActionSettingsSet::CombatIdle},
        {"Walk", &LucianActionSettingsSet::Walk},
        {"Jog", &LucianActionSettingsSet::Jog},
        {"Run", &LucianActionSettingsSet::Run},
        {"RunTurn180", &LucianActionSettingsSet::RunTurn180},
        {"DashForward", &LucianActionSettingsSet::DashForward},
        {"DashBackward", &LucianActionSettingsSet::DashBackward},
        {"AttackA", &LucianActionSettingsSet::AttackA},
        {"AttackB", &LucianActionSettingsSet::AttackB},
        {"AttackC", &LucianActionSettingsSet::AttackC},
        {"JumpStart", &LucianActionSettingsSet::JumpStart},
        {"AirIdle", &LucianActionSettingsSet::AirIdle},
        {"Land", &LucianActionSettingsSet::Land},
        {"DoubleJump", &LucianActionSettingsSet::DoubleJump},
        {"HeavyAttack", &LucianActionSettingsSet::HeavyAttack},
        {"AirHeavyAttack", &LucianActionSettingsSet::AirHeavyAttack},
    };
    using AnimationMember = LucianAnimationDefinition LucianAnimationDefinitionSet::*;
    constexpr std::pair<const char*, AnimationMember> kAnimations[] = {
        {"Idle", &LucianAnimationDefinitionSet::Idle},
        {"CombatIdle", &LucianAnimationDefinitionSet::CombatIdle},
        {"Walk", &LucianAnimationDefinitionSet::Walk},
        {"Jog", &LucianAnimationDefinitionSet::Jog},
        {"Run", &LucianAnimationDefinitionSet::Run},
        {"RunTurn180", &LucianAnimationDefinitionSet::RunTurn180},
        {"DashForward", &LucianAnimationDefinitionSet::DashForward},
        {"DashBackward", &LucianAnimationDefinitionSet::DashBackward},
        {"AttackA", &LucianAnimationDefinitionSet::AttackA},
        {"AttackARecovery", &LucianAnimationDefinitionSet::AttackARecovery},
        {"AttackB", &LucianAnimationDefinitionSet::AttackB},
        {"AttackBRecovery", &LucianAnimationDefinitionSet::AttackBRecovery},
        {"AttackC", &LucianAnimationDefinitionSet::AttackC},
        {"JumpStart", &LucianAnimationDefinitionSet::JumpStart},
        {"AirIdle", &LucianAnimationDefinitionSet::AirIdle},
        {"Land", &LucianAnimationDefinitionSet::Land},
        {"HeavyAttack", &LucianAnimationDefinitionSet::HeavyAttack},
        {"AirHeavyAttack", &LucianAnimationDefinitionSet::AirHeavyAttack},
    };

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

    bool SelectAnimation(const char* label, LucianAnimationState& state)
    {
        bool isChanged = false;
        if (ImGui::BeginCombo(label, LucianAnimationTransitions::GetStateName(state)))
        {
            for (std::size_t index = 0; index < std::size(kAnimations); ++index)
            {
                if (ImGui::Selectable(kAnimations[index].first, static_cast<std::size_t>(state) == index))
                {
                    state = static_cast<LucianAnimationState>(index);
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    bool SelectPhase(const char* label, std::optional<LucianPhase>& phase, const LucianActionSettings& action)
    {
        bool isChanged = false;
        const char* selected = phase ? kPhaseNames[static_cast<int>(*phase)] : "Whole action";
        if (ImGui::BeginCombo(label, selected))
        {
            if (ImGui::Selectable("Whole action", !phase))
            {
                phase.reset();
                isChanged = true;
            }
            for (const LucianActionPhaseSettings& entry : action.Phases)
                if (ImGui::Selectable(kPhaseNames[static_cast<int>(entry.Name)], phase == entry.Name))
                {
                    phase = entry.Name;
                    isChanged = true;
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
        isChanged |= Number("Knockback seconds", attack.KnockbackSeconds);
        isChanged |= Number("Shake distance", attack.ShakeDistance);
        isChanged |= Number("Shake seconds", attack.ShakeSeconds);
        return isChanged;
    }

    bool DrawPhases(LucianActionSettings& action)
    {
        bool isChanged = false;
        if (!ImGui::CollapsingHeader("Phases and playback", ImGuiTreeNodeFlags_DefaultOpen)) return false;
        ImGui::TextWrapped("Phase names and end rules belong to the action. Playback ranges use clip ratios; duration uses real seconds.");
        for (LucianActionPhaseSettings& phase : action.Phases)
        {
            ImGui::PushID(static_cast<int>(phase.Name));
            if (ImGui::TreeNodeEx(kPhaseNames[static_cast<int>(phase.Name)], ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Text("Ends: %s", kEndNames[static_cast<int>(phase.End)]);
                isChanged |= SelectAnimation("Animation", phase.Animation);
                isChanged |= Number("Playback speed", phase.Playback.PlaybackSpeed);
                isChanged |= ImGui::SliderFloat("Start clip ratio", &phase.Playback.StartNormalizedTime, 0.0f, 1.0f, "%.4f");
                isChanged |= ImGui::SliderFloat("Hold clip ratio", &phase.Playback.HoldNormalizedTime, 0.0f, 1.0f, "%.4f");
                isChanged |= Number("Duration seconds (0 = full clip)", phase.DurationSeconds);
                isChanged |= Number("Move cancel tail seconds", phase.MoveCancelTailSeconds);
                isChanged |= ImGui::Checkbox("Allow ledge fall", &phase.IsLedgeFallAllowed);
                isChanged |= Number("Forward distance", phase.ForwardDistance);
                isChanged |= ImGui::SliderFloat("Move start clip ratio", &phase.MoveStartNormalizedTime, 0.0f, 1.0f, "%.4f");
                isChanged |= ImGui::SliderFloat("Move end clip ratio", &phase.MoveEndNormalizedTime, 0.0f, 1.0f, "%.4f");
                isChanged |= Number("Rise height", phase.RiseHeight);
                isChanged |= Number("Fall speed", phase.FallSpeed);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        return isChanged;
    }

    bool DrawEvents(LucianActionSettings& action)
    {
        if (!ImGui::CollapsingHeader("Events")) return false;
        ImGui::PushID("Events");
        bool isChanged = false;
        int remove = -1;
        for (std::size_t index = 0; index < action.Events.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianActionEventDefinition& event = action.Events[index];
            isChanged |= Text("Event name", event.Name);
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
                else if (!event.Phase && !action.Phases.empty())
                {
                    event.Phase = action.Phases.front().Name;
                }
                isChanged = true;
            }
            if (event.TimeBasis != LucianEventTime::ActionRatio)
            {
                const char* selected = event.Phase ? kPhaseNames[static_cast<int>(*event.Phase)] : "Select phase";
                if (ImGui::BeginCombo("Phase", selected))
                {
                    for (const LucianActionPhaseSettings& phase : action.Phases)
                        if (ImGui::Selectable(kPhaseNames[static_cast<int>(phase.Name)], event.Phase == phase.Name))
                        {
                            event.Phase = phase.Name;
                            isChanged = true;
                        }
                    ImGui::EndCombo();
                }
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
            if (event.Name.starts_with("Effect:"))
            {
                isChanged |= ImGui::InputFloat3("Local offset", &event.Offset.x);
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
            action.Events.erase(action.Events.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add event"))
        {
            action.Events.emplace_back();
            isChanged = true;
        }
        ImGui::TextWrapped("HitboxOn / HitboxOff, Sound:<sounds.json name>, Effect:<particles.json name>. Ratios need fixed durations; use phase seconds for indefinite phases.");
        ImGui::PopID();
        return isChanged;
    }

    bool DrawCancelWindows(LucianActionSettings& action)
    {
        if (!ImGui::CollapsingHeader("Cancel windows")) return false;
        ImGui::PushID("CancelWindows");
        bool isChanged = false;
        int remove = -1;
        constexpr std::pair<const char*, LucianActionState> targets[] = {
            {"DashForward", LucianActionState::DashForward}, {"DashBackward", LucianActionState::DashBackward}, {"JumpStart", LucianActionState::JumpStart}};
        for (std::size_t index = 0; index < action.CancelWindows.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianActionCancelWindowSettings& window = action.CancelWindows[index];
            isChanged |= SelectPhase("Timeline", window.Phase, action);
            isChanged |= ImGui::SliderFloat(window.Phase ? "Start phase ratio" : "Start action ratio", &window.StartProgress, 0.0f, 1.0f, "%.4f");
            isChanged |= ImGui::SliderFloat(window.Phase ? "End phase ratio" : "End action ratio", &window.EndProgress, 0.0f, 1.0f, "%.4f");
            for (const auto& [name, target] : targets)
            {
                bool isEnabled = std::find(window.Targets.begin(), window.Targets.end(), target) != window.Targets.end();
                if (ImGui::Checkbox(name, &isEnabled))
                {
                    if (isEnabled)
                    {
                        window.Targets.push_back(target);
                    }
                    else
                    {
                        std::erase(window.Targets, target);
                    }
                    isChanged = true;
                }
            }
            if (ImGui::Button("Remove window"))
            {
                remove = static_cast<int>(index);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0)
        {
            action.CancelWindows.erase(action.CancelWindows.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add window"))
        {
            action.CancelWindows.emplace_back();
            isChanged = true;
        }
        ImGui::PopID();
        return isChanged;
    }

    void FileControls(LucianSettingsEditor& editor, LucianCharacter& character, bool isActions)
    {
        using Command = LucianSettingsEditor::Command;
        ImGui::TextWrapped("Edits are a draft. Apply stops the current action and rebuilds animation / effect resources. Lucian must be alive and grounded.");
        ImGui::BeginDisabled(editor.IsPending());
        if (ImGui::Button("Apply"))
        {
            editor.Request(isActions ? Command::ApplyActions : Command::ApplyAnimations, character.GetId());
        }
        ImGui::SameLine();
        if (ImGui::Button("Save"))
        {
            editor.Request(isActions ? Command::SaveActions : Command::SaveAnimations, character.GetId());
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload saved"))
        {
            ImGui::OpenPopup("Reload saved settings?");
        }
        if (ImGui::BeginPopupModal("Reload saved settings?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Replace this tab's draft with the saved settings and apply them?");
            if (ImGui::Button("Reload"))
            {
                editor.Request(isActions ? Command::ReloadActions : Command::ReloadAnimations, character.GetId());
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        const bool isModified = isActions ? editor.IsActionsModified : editor.IsAnimationsModified;
        ImGui::TextUnformatted(isModified ? "Unsaved draft changes" : "No unsaved draft edits");
        ImGui::TextDisabled("%s", isActions ? "assets/settings/lucian.json (actions only)" : "assets/animation_settings/lucian_animations.json");
        ImGui::TextWrapped("%s", editor.Message.c_str());
        ImGui::Separator();
    }
}

void ImGui_LucianSettings::DrawActions(LucianSettingsEditor& editor, LucianCharacter& character)
{
    editor.Initialize(character);
    ImGui::PushID("Actions");
    FileControls(editor, character, true);
    static int selected = 0;
    if (ImGui::BeginCombo("Action", kActions[selected].first))
    {
        for (int index = 0; index < static_cast<int>(std::size(kActions)); ++index)
            if (ImGui::Selectable(kActions[index].first, index == selected))
            {
                selected = index;
            }
        ImGui::EndCombo();
    }
    LucianActionSettings& action = editor.Actions.*kActions[selected].second;
    bool isChanged = DrawPhases(action);
    if (ImGui::CollapsingHeader("Movement and input"))
    {
        isChanged |= Number("Start Speed", action.StartSpeed);
        isChanged |= Number("Max Speed", action.MaxSpeed);
        isChanged |= Number("Acceleration", action.Acceleration);
        isChanged |= Number("Deceleration", action.Deceleration);
        isChanged |= Number("Turn Degrees Per Second", action.TurnDegreesPerSecond);
        isChanged |= Number("Minimum Turn Speed Scale", action.MinimumTurnSpeedScale);
        isChanged |= Number("Acceleration Seconds", action.AccelerationSeconds);
        isChanged |= Number("Deceleration Seconds", action.DecelerationSeconds);
        isChanged |= Number("Timeout Seconds", action.TimeoutSeconds);
        isChanged |= Number("Direction Memory Seconds", action.DirectionMemorySeconds);
        isChanged |= Number("Direction Dot", action.DirectionDot);
        isChanged |= Number("Turn Seconds", action.TurnSeconds);
        isChanged |= Number("Combo Input Lead Seconds", action.ComboInputLeadSeconds);
        isChanged |= Number("Combo gate (action ratio)", action.ComboGate);
        isChanged |= Number("Jump Velocity", action.JumpVelocity);
        isChanged |= Number("Input Buffer Seconds", action.InputBufferSeconds);
    }
    if (ImGui::CollapsingHeader("Attack and hitbox"))
    {
        isChanged |= ImGui::InputFloat3("Hitbox local center", &action.AttackHitboxCenter.x);
        isChanged |= Number("Hitbox radius", action.AttackHitboxRadius);
        isChanged |= DrawAttack(action.Attack);
    }
    isChanged |= DrawEvents(action);
    isChanged |= DrawCancelWindows(action);
    if (ImGui::CollapsingHeader("Charge levels"))
    {
        int remove = -1;
        for (std::size_t index = 0; index < action.ChargeLevels.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= Number("Minimum held seconds", action.ChargeLevels[index].MinSeconds);
            isChanged |= DrawAttack(action.ChargeLevels[index].Attack);
            if (ImGui::Button("Remove level"))
            {
                remove = static_cast<int>(index);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0)
        {
            action.ChargeLevels.erase(action.ChargeLevels.begin() + remove);
            isChanged = true;
        }
        if (ImGui::Button("Add charge level"))
        {
            action.ChargeLevels.push_back({0.0f, action.Attack});
            isChanged = true;
        }
        ImGui::TextWrapped("Only Hold phases use charge levels. Minimum times must be positive and increasing.");
    }
    if (isChanged)
    {
        editor.IsActionsModified = true;
        editor.Message.clear();
    }
    if (!editor.Actions.IsValid())
    {
        ImGui::TextWrapped("Draft has invalid values or incompatible phase rules. Correct these before applying.");
    }
    ImGui::PopID();
}

void ImGui_LucianSettings::DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character)
{
    editor.Initialize(character);
    ImGui::PushID("Animations");
    FileControls(editor, character, false);
    static LucianAnimationState selected = LucianAnimationState::Idle;
    SelectAnimation("Animation", selected);
    LucianAnimationDefinition& animation = editor.Animations.*kAnimations[static_cast<std::size_t>(selected)].second;
    bool isChanged = Text("Animation file", animation.AnimationFile);
    ImGui::TextDisabled("Relative to assets/model/DrHeart_Lucian_SF/");
    isChanged |= ImGui::Checkbox("Loop", &animation.IsLooping);
    isChanged |= ImGui::Checkbox("Foot IK enabled", &animation.IsFootIKEnabled);
    isChanged |= Number("Foot IK search down", animation.FootIKSearchDown);
    isChanged |= Number("Foot IK contact range", animation.FootIKContactRange);
    isChanged |= Number("Model yaw offset (degrees)", animation.ModelYawOffsetDegrees);
    if (isChanged)
    {
        editor.IsAnimationsModified = true;
        editor.Message.clear();
    }
    ImGui::TextWrapped("Playback speed and clip range belong to Actions. Preview uses the last applied settings.");
    ImGui::BeginDisabled(!character.IsAlive() || editor.IsPending());
    if (ImGui::Button("Play selected animation"))
    {
        character.StartAnimationPreview(selected);
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop preview"))
    {
        character.StopAnimationPreview();
    }
    LucianAnimationController& controller = character.GetAnimationController();
    ImGui::BeginDisabled(!controller.IsPreviewing());
    float time = controller.GetNormalizedTime();
    if (ImGui::SliderFloat("Preview clip ratio", &time, 0.0f, 1.0f, "%.4f"))
    {
        controller.SeekPreview(time);
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::PopID();
}
