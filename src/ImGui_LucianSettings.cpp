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

    bool DrawTime(float& progress, std::optional<float>& seconds, bool indefinite, const char* ratioLabel)
    {
        bool changed = false;
        if (indefinite || seconds)
        {
            bool useSeconds = seconds.has_value();
            if (ImGui::Checkbox("Use seconds", &useSeconds))
            {
                if (useSeconds) { seconds = 0.0f; progress = 0.0f; }
                else seconds.reset();
                changed = true;
            }
        }
        if (seconds) changed |= Number("Time (seconds, > 0)", *seconds);
        else changed |= ImGui::SliderFloat(ratioLabel, &progress, 0.0f, 1.0f, "%.4f");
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

    bool DrawEffects(LucianActionPhaseSettings& phase)
    {
        bool changed = false;
        if (!ImGui::TreeNode("Particle effects")) return false;
        const bool indefinite = phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time;
        int remove = -1;
        for (std::size_t index = 0; index < phase.Effects.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            LucianPhaseEffectSettings& effect = phase.Effects[index];
            changed |= Text("Effect name", effect.Effect);
            changed |= DrawTime(effect.Progress, effect.Seconds, indefinite, "Phase ratio");
            changed |= ImGui::InputFloat3("Local offset", &effect.Offset.x);
            if (ImGui::Button("Remove effect")) remove = static_cast<int>(index);
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0) { phase.Effects.erase(phase.Effects.begin() + remove); changed = true; }
        if (ImGui::Button("Add effect")) { phase.Effects.emplace_back(); changed = true; }
        ImGui::TextDisabled("Effect names come from assets/settings/particles.json.");
        ImGui::TreePop();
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
                changed |= DrawEffects(phase);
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
            changed |= SelectPhase("Timeline", event.Phase, action);
            const LucianActionPhaseSettings* phase = event.Phase ? action.FindPhase(*event.Phase) : nullptr;
            const bool indefinite = phase && phase->End != LucianPhaseEnd::Animation && phase->End != LucianPhaseEnd::Time;
            changed |= DrawTime(event.Progress, event.Seconds, indefinite, event.Phase ? "Phase ratio" : "Action ratio");
            if (ImGui::Button("Remove event")) remove = static_cast<int>(index);
            ImGui::Separator();
            ImGui::PopID();
        }
        if (remove >= 0) { action.Events.erase(action.Events.begin() + remove); changed = true; }
        if (ImGui::Button("Add event")) { action.Events.emplace_back(); changed = true; }
        ImGui::TextWrapped("Use names handled by the action, such as HitboxOn / HitboxOff. Indefinite phases allow ratio 0 or a positive time in seconds.");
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
        ImGui::TextDisabled("%s", actions ? "assets/settings/lucian.json (actions only)" : "assets/anim/lucian_animations.json");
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
