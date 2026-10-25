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
        bool changed = false;
        if (ImGui::BeginCombo(label, LucianAnimationTransitions::GetStateName(state)))
        {
            for (std::size_t index = 0; index < std::size(kAnimations); ++index)
            {
                if (ImGui::Selectable(kAnimations[index].first, static_cast<std::size_t>(state) == index))
                { state = static_cast<LucianAnimationState>(index); changed = true; }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    bool SelectPhase(const char* label, std::optional<LucianPhase>& phase, const LucianActionSettings& action)
    {
        bool changed = false;
        const char* selected = phase ? kPhaseNames[static_cast<int>(*phase)] : "Whole action";
        if (ImGui::BeginCombo(label, selected))
        {
            if (ImGui::Selectable("Whole action", !phase)) { phase.reset(); changed = true; }
            for (const LucianActionPhaseSettings& entry : action.Phases)
                if (ImGui::Selectable(kPhaseNames[static_cast<int>(entry.Name)], phase == entry.Name))
                { phase = entry.Name; changed = true; }
            ImGui::EndCombo();
        }
        return changed;
    }

    bool DrawAttack(AttackSettings& attack)
    {
        bool changed = ImGui::InputInt("Damage", &attack.Damage);
        int type = static_cast<int>(attack.Type);
        if (ImGui::Combo("Attack type", &type, "Melee\0Ranged\0"))
        { attack.Type = static_cast<AttackType>(type); changed = true; }
        int strength = static_cast<int>(attack.Strength);
        if (ImGui::Combo("Hit strength", &strength, "None\0Light\0Medium\0Heavy\0"))
        { attack.Strength = static_cast<HitStrength>(strength); changed = true; }
        changed |= Number("Knockback speed", attack.KnockbackSpeed);
        changed |= Number("Launch speed", attack.LaunchSpeed);
        changed |= Number("Knockback seconds", attack.KnockbackSeconds);
        changed |= Number("Shake distance", attack.ShakeDistance);
        changed |= Number("Shake seconds", attack.ShakeSeconds);
        return changed;
    }

    bool DrawPhases(LucianActionSettings& action)
    {
        bool changed = false;
        if (!ImGui::CollapsingHeader("Phases and playback", ImGuiTreeNodeFlags_DefaultOpen)) return false;
        ImGui::TextWrapped("Phase names and end rules belong to the action. Playback ranges use clip ratios; duration uses real seconds.");
        for (LucianActionPhaseSettings& phase : action.Phases)
        {
            ImGui::PushID(static_cast<int>(phase.Name));
            if (ImGui::TreeNodeEx(kPhaseNames[static_cast<int>(phase.Name)], ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Text("Ends: %s", kEndNames[static_cast<int>(phase.End)]);
                changed |= SelectAnimation("Animation", phase.Animation);
                changed |= Number("Playback speed", phase.Playback.PlaybackSpeed);
                changed |= ImGui::SliderFloat("Start clip ratio", &phase.Playback.StartNormalizedTime, 0.0f, 1.0f, "%.4f");
                changed |= ImGui::SliderFloat("Hold clip ratio", &phase.Playback.HoldNormalizedTime, 0.0f, 1.0f, "%.4f");
                changed |= Number("Duration seconds (0 = full clip)", phase.DurationSeconds);
                changed |= Number("Move cancel tail seconds", phase.MoveCancelTailSeconds);
                changed |= ImGui::Checkbox("Allow ledge fall", &phase.AllowLedgeFall);
                changed |= Number("Forward distance", phase.ForwardDistance);
                changed |= ImGui::SliderFloat("Move start clip ratio", &phase.MoveStartNormalizedTime, 0.0f, 1.0f, "%.4f");
                changed |= ImGui::SliderFloat("Move end clip ratio", &phase.MoveEndNormalizedTime, 0.0f, 1.0f, "%.4f");
                changed |= Number("Rise height", phase.RiseHeight);
                changed |= Number("Fall speed", phase.FallSpeed);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        return changed;
    }

    bool DrawEvents(LucianActionSettings& action)
    {
        if (!ImGui::CollapsingHeader("Events")) return false;
        ImGui::PushID("Events");
        bool changed = false;
        int remove = -1;
        for (std::size_t index = 0; index < action.Events.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianActionEventDefinition& event = action.Events[index];
            changed |= Text("Event name", event.Name);
            int basis = static_cast<int>(event.TimeBasis);
            if (ImGui::Combo("Time basis", &basis, "Action ratio\0Phase ratio\0Phase seconds\0Full clip ratio\0"))
            {
                event.TimeBasis = static_cast<LucianEventTime>(basis);
                event.Time = 0.0f;
                event.Repeat = LucianEventRepeat::Once;
                if (event.TimeBasis == LucianEventTime::ActionRatio) event.Phase.reset();
                else if (!event.Phase && !action.Phases.empty()) event.Phase = action.Phases.front().Name;
                changed = true;
            }
            if (event.TimeBasis != LucianEventTime::ActionRatio)
            {
                const char* selected = event.Phase ? kPhaseNames[static_cast<int>(*event.Phase)] : "Select phase";
                if (ImGui::BeginCombo("Phase", selected))
                {
                    for (const LucianActionPhaseSettings& phase : action.Phases)
                        if (ImGui::Selectable(kPhaseNames[static_cast<int>(phase.Name)], event.Phase == phase.Name))
                        { event.Phase = phase.Name; changed = true; }
                    ImGui::EndCombo();
                }
            }
            constexpr const char* labels[] = {"atActionRatio", "atPhaseRatio", "atPhaseSeconds", "atClipRatio"};
            if (event.TimeBasis == LucianEventTime::PhaseSeconds) changed |= Number(labels[basis], event.Time);
            else changed |= ImGui::SliderFloat(labels[basis], &event.Time, 0.0f, 1.0f, "%.4f");
            if (event.TimeBasis == LucianEventTime::ClipRatio)
            {
                int repeat = static_cast<int>(event.Repeat);
                if (ImGui::Combo("Repeat", &repeat, "Once\0Each loop\0"))
                { event.Repeat = static_cast<LucianEventRepeat>(repeat); changed = true; }
                ImGui::TextDisabled("Full clip position; start / hold do not rescale it.");
            }
            if (event.Name.starts_with("Effect:")) changed |= ImGui::InputFloat3("Local offset", &event.Offset.x);
            if (ImGui::Button("Remove event")) remove = static_cast<int>(index);
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0) { action.Events.erase(action.Events.begin() + remove); changed = true; }
        if (ImGui::Button("Add event")) { action.Events.emplace_back(); changed = true; }
        ImGui::TextWrapped("HitboxOn / HitboxOff, Sound:<sounds.json name>, Effect:<particles.json name>. Ratios need fixed durations; use phase seconds for indefinite phases.");
        ImGui::PopID();
        return changed;
    }

    bool DrawCancelWindows(LucianActionSettings& action)
    {
        if (!ImGui::CollapsingHeader("Cancel windows")) return false;
        ImGui::PushID("CancelWindows");
        bool changed = false;
        int remove = -1;
        constexpr std::pair<const char*, LucianActionState> targets[] = {
            {"DashForward", LucianActionState::DashForward}, {"DashBackward", LucianActionState::DashBackward}, {"JumpStart", LucianActionState::JumpStart}};
        for (std::size_t index = 0; index < action.CancelWindows.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianActionCancelWindowSettings& window = action.CancelWindows[index];
            changed |= SelectPhase("Timeline", window.Phase, action);
            changed |= ImGui::SliderFloat(window.Phase ? "Start phase ratio" : "Start action ratio", &window.StartProgress, 0.0f, 1.0f, "%.4f");
            changed |= ImGui::SliderFloat(window.Phase ? "End phase ratio" : "End action ratio", &window.EndProgress, 0.0f, 1.0f, "%.4f");
            for (const auto& [name, target] : targets)
            {
                bool enabled = std::find(window.Targets.begin(), window.Targets.end(), target) != window.Targets.end();
                if (ImGui::Checkbox(name, &enabled))
                {
                    if (enabled) window.Targets.push_back(target);
                    else std::erase(window.Targets, target);
                    changed = true;
                }
            }
            if (ImGui::Button("Remove window")) remove = static_cast<int>(index);
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0) { action.CancelWindows.erase(action.CancelWindows.begin() + remove); changed = true; }
        if (ImGui::Button("Add window")) { action.CancelWindows.emplace_back(); changed = true; }
        ImGui::PopID();
        return changed;
    }

    void FileControls(LucianSettingsEditor& editor, LucianCharacter& character, bool actions)
    {
        using Command = LucianSettingsEditor::Command;
        ImGui::TextWrapped("Edits are a draft. Apply stops the current action and rebuilds animation / effect resources. Lucian must be alive and grounded.");
        ImGui::BeginDisabled(editor.IsPending());
        if (ImGui::Button("Apply")) editor.Request(actions ? Command::ApplyActions : Command::ApplyAnimations, character.GetId());
        ImGui::SameLine();
        if (ImGui::Button("Save")) editor.Request(actions ? Command::SaveActions : Command::SaveAnimations, character.GetId());
        ImGui::SameLine();
        if (ImGui::Button("Reload saved")) ImGui::OpenPopup("Reload saved settings?");
        if (ImGui::BeginPopupModal("Reload saved settings?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Replace this tab's draft with the saved settings and apply them?");
            if (ImGui::Button("Reload"))
            {
                editor.Request(actions ? Command::ReloadActions : Command::ReloadAnimations, character.GetId());
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        const bool modified = actions ? editor.ActionsModified : editor.AnimationsModified;
        ImGui::TextUnformatted(modified ? "Unsaved draft changes" : "No unsaved draft edits");
        ImGui::TextDisabled("%s", actions ? "assets/settings/lucian.json (actions only)" : "assets/animation_settings/lucian_animations.json");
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
            if (ImGui::Selectable(kActions[index].first, index == selected)) selected = index;
        ImGui::EndCombo();
    }
    LucianActionSettings& action = editor.Actions.*kActions[selected].second;
    bool changed = DrawPhases(action);
    if (ImGui::CollapsingHeader("Movement and input"))
    {
        changed |= Number("Start Speed", action.StartSpeed);
        changed |= Number("Max Speed", action.MaxSpeed);
        changed |= Number("Acceleration", action.Acceleration);
        changed |= Number("Deceleration", action.Deceleration);
        changed |= Number("Turn Degrees Per Second", action.TurnDegreesPerSecond);
        changed |= Number("Minimum Turn Speed Scale", action.MinimumTurnSpeedScale);
        changed |= Number("Acceleration Seconds", action.AccelerationSeconds);
        changed |= Number("Deceleration Seconds", action.DecelerationSeconds);
        changed |= Number("Timeout Seconds", action.TimeoutSeconds);
        changed |= Number("Direction Memory Seconds", action.DirectionMemorySeconds);
        changed |= Number("Direction Dot", action.DirectionDot);
        changed |= Number("Turn Seconds", action.TurnSeconds);
        changed |= Number("Combo Input Lead Seconds", action.ComboInputLeadSeconds);
        changed |= Number("Combo gate (action ratio)", action.ComboGate);
        changed |= Number("Jump Velocity", action.JumpVelocity);
        changed |= Number("Input Buffer Seconds", action.InputBufferSeconds);
    }
    if (ImGui::CollapsingHeader("Attack and hitbox"))
    {
        changed |= ImGui::InputFloat3("Hitbox local center", &action.AttackHitboxCenter.x);
        changed |= Number("Hitbox radius", action.AttackHitboxRadius);
        changed |= DrawAttack(action.Attack);
    }
    changed |= DrawEvents(action);
    changed |= DrawCancelWindows(action);
    if (ImGui::CollapsingHeader("Charge levels"))
    {
        int remove = -1;
        for (std::size_t index = 0; index < action.ChargeLevels.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            changed |= Number("Minimum held seconds", action.ChargeLevels[index].MinSeconds);
            changed |= DrawAttack(action.ChargeLevels[index].Attack);
            if (ImGui::Button("Remove level")) remove = static_cast<int>(index);
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0) { action.ChargeLevels.erase(action.ChargeLevels.begin() + remove); changed = true; }
        if (ImGui::Button("Add charge level"))
        { action.ChargeLevels.push_back({0.0f, action.Attack}); changed = true; }
        ImGui::TextWrapped("Only Hold phases use charge levels. Minimum times must be positive and increasing.");
    }
    if (changed) { editor.ActionsModified = true; editor.Message.clear(); }
    if (!editor.Actions.IsValid()) ImGui::TextWrapped("Draft has invalid values or incompatible phase rules. Correct these before applying.");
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
    bool changed = Text("Animation file", animation.AnimationFile);
    ImGui::TextDisabled("Relative to assets/model/DrHeart_Lucian_SF/");
    changed |= ImGui::Checkbox("Loop", &animation.Loop);
    changed |= ImGui::Checkbox("Foot IK enabled", &animation.FootIKEnabled);
    changed |= Number("Foot IK search down", animation.FootIKSearchDown);
    changed |= Number("Foot IK contact range", animation.FootIKContactRange);
    changed |= Number("Model yaw offset (degrees)", animation.ModelYawOffsetDegrees);
    if (changed) { editor.AnimationsModified = true; editor.Message.clear(); }
    ImGui::TextWrapped("Playback speed and clip range belong to Actions. Preview uses the last applied settings.");
    ImGui::BeginDisabled(!character.IsAlive() || editor.IsPending());
    if (ImGui::Button("Play selected animation")) character.StartAnimationPreview(selected);
    ImGui::SameLine();
    if (ImGui::Button("Stop preview")) character.StopAnimationPreview();
    LucianAnimationController& controller = character.GetAnimationController();
    ImGui::BeginDisabled(!controller.IsPreviewing());
    float time = controller.GetNormalizedTime();
    if (ImGui::SliderFloat("Preview clip ratio", &time, 0.0f, 1.0f, "%.4f")) controller.SeekPreview(time);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::PopID();
}
