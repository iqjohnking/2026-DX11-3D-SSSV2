#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"

namespace
{
    using State = LucianAnimationState;
    struct EditorState
    {
        std::uint64_t Owner = 0;
        State From = State::AttackARecovery;
        State To = State::CombatIdle;
        std::string Message;
        // Inspector と同じドックのタブなので、開く要求時は前面へ切り替える。
        bool IsFocusRequested = false;
    };
    EditorState s_Editor;
    // AnimationTransitionStartMode の並び順。
    constexpr const char* kStartModeNames = "Immediate\0Early Exit Time\0Before Action End\0";

    LucianCharacter* FindCharacter(std::uint64_t id)
    {
        const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
        if (!objects) return nullptr;

        return dynamic_cast<LucianCharacter*>(objects->FindObject(id));
    }

    void StopPreview(LucianCharacter* character)
    {
        if (character && character->GetAnimationController().IsPreviewing())
        {
            character->StopAnimationPreview();
        }
    }

    void SelectState(const char* label, State& animationState)
    {
        if (ImGui::BeginCombo(label, LucianAnimationTransitions::GetAnimationStateName(animationState)))
        {
            for (std::size_t index = 0; index < static_cast<std::size_t>(State::Count); ++index)
            {
                const State candidate = static_cast<State>(index);
                if (ImGui::Selectable(LucianAnimationTransitions::GetAnimationStateName(candidate), animationState == candidate))
                {
                    animationState = candidate;
                }
            }
            ImGui::EndCombo();
        }
    }

    void DrawTimeline(
        const LucianAnimationController& animationController,
        State fromAnimation,
        State toAnimation,
        const AnimationTransitionSettings& settings)
    {
        constexpr float kPreviewHeight = 180.0f;
        constexpr float kLabelWidth = 128.0f;
        constexpr float kTimelinePixelsPerSecond = 800.0f;
        const bool isChildVisible = ImGui::BeginChild(
            "Transition Timeline##AnimationTransitionPreview",
            ImVec2(0.0f, kPreviewHeight),
            ImGuiChildFlags_Border | ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_HorizontalScrollbar);
        if (isChildVisible)
        {
            if (fromAnimation == toAnimation)
            {
                ImGui::TextDisabled("Select two different states to preview the transition.");
            }
            else
            {
                using AnimationController = LucianAnimationController;
                const float sourceDuration = std::max(animationController.GetFullClipSeconds(fromAnimation), 0.001f);
                const float targetDuration = std::max(animationController.GetFullClipSeconds(toAnimation), 0.001f);
                // Immediate と BeforeActionEnd は、A の再生位置ではなくActionの終わり・割り込みで始まるため、A の長さは決まらない。
                const bool isImmediate = settings.StartMode != AnimationTransitionStartMode::EarlyExit;
                const float transitionStart = isImmediate
                    ? 0.0f
                    : sourceDuration * settings.ExitClipRatio;
                const float targetOffset = targetDuration * settings.TargetStartClipRatio;
                const float blendEnd = transitionStart + settings.BlendSeconds;
                const float sourceEnd = isImmediate ? blendEnd : std::max(sourceDuration, blendEnd);
                const float targetEnd = transitionStart + std::max(targetDuration - targetOffset, settings.BlendSeconds);
                const float timelineDuration = std::max({sourceEnd, targetEnd, 0.1f});

                const char* startDescription = "Immediate: 0 s = switch request (end or interrupt)";
                char startBuffer[64]{};
                if (settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd)
                {
                    startDescription = "Before action end: 0 s = action end - blend seconds";
                }
                else if (settings.StartMode == AnimationTransitionStartMode::EarlyExit)
                {
                    std::snprintf(startBuffer, sizeof(startBuffer), "Early blend at %.0f%% of A", settings.ExitClipRatio * 100.0f);
                    startDescription = startBuffer;
                }
                ImGui::Text(
                    "%s  |  Blend %.2f s  |  B starts at %.0f%%",
                    startDescription,
                    settings.BlendSeconds,
                    settings.TargetStartClipRatio * 100.0f);

                // ponytail: 固定の時間倍率と標準スクロールを使う。長いアニメーションの拡縮が必要になったら Zoom を追加する。
                // Immediate の要求前の長さは入力や動作終了で変わるため、時間目盛りのない区間で示す。
                const float sourceLeadWidth = isImmediate ? 112.0f : 0.0f;
                const float timelineWidth = timelineDuration * kTimelinePixelsPerSecond;
                const float availableCanvasWidth = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
                const ImVec2 canvasPosition = ImGui::GetCursorScreenPos();
                const ImVec2 canvasSize(std::max(availableCanvasWidth, kLabelWidth + sourceLeadWidth + timelineWidth + 8.0f), 116.0f);
                ImGui::InvisibleButton("Transition Timeline Canvas##AnimationTransitionPreview", canvasSize);
                ImDrawList* drawList = ImGui::GetWindowDrawList();
                const ImGuiStyle& style = ImGui::GetStyle();
                auto colorWithAlpha = [&style](ImGuiCol colorIndex, float alpha)
                {
                    ImVec4 color = style.Colors[colorIndex];
                    color.w *= alpha;
                    return ImGui::ColorConvertFloat4ToU32(color);
                };

                const float sourceLeft = canvasPosition.x + kLabelWidth;
                const float plotLeft = sourceLeft + sourceLeadWidth;
                const float plotRight = plotLeft + timelineWidth;
                const float plotWidth = std::max(timelineWidth, 1.0f);
                const float axisY = canvasPosition.y + 17.0f;
                const float sourceTop = canvasPosition.y + 37.0f;
                const float targetTop = canvasPosition.y + 75.0f;
                const float laneHeight = 21.0f;
                auto timeToX = [plotLeft, plotWidth, timelineDuration](float seconds)
                { return plotLeft + std::clamp(seconds / timelineDuration, 0.0f, 1.0f) * plotWidth; };

                const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
                const ImU32 mutedColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                const ImU32 gridColor = colorWithAlpha(ImGuiCol_Separator, 0.65f);
                const ImU32 laneColor = colorWithAlpha(ImGuiCol_FrameBg, 1.0f);
                const ImU32 sourceColor = colorWithAlpha(ImGuiCol_PlotHistogram, 0.78f);
                const ImU32 targetColor = colorWithAlpha(ImGuiCol_SliderGrabActive, 0.90f);
                const ImU32 blendColor = colorWithAlpha(ImGuiCol_HeaderHovered, 0.45f);
                const ImU32 markerColor = ImGui::GetColorU32(ImGuiCol_CheckMark);

                for (int tick = 0; tick <= 2; ++tick)
                {
                    const float ratio = static_cast<float>(tick) / 2.0f;
                    const float x = plotLeft + plotWidth * ratio;
                    drawList->AddLine(ImVec2(x, axisY), ImVec2(x, targetTop + laneHeight), gridColor);
                    char timeLabel[24]{};
                    std::snprintf(timeLabel, sizeof(timeLabel), "%.2f s", timelineDuration * ratio);
                    const ImVec2 labelSize = ImGui::CalcTextSize(timeLabel);
                    float labelX = x - labelSize.x * 0.5f;
                    if (tick == 0)
                    {
                        labelX = x;
                    }
                    else if (tick == 2)
                    {
                        labelX = x - labelSize.x;
                    }
                    drawList->AddText(ImVec2(labelX, canvasPosition.y), mutedColor, timeLabel);
                }

                const float transitionStartX = timeToX(transitionStart);
                const float blendEndX = timeToX(blendEnd);
                drawList->AddRectFilled(
                    ImVec2(plotLeft, sourceTop),
                    ImVec2(timeToX(sourceEnd), sourceTop + laneHeight),
                    laneColor);
                drawList->AddRectFilled(
                    ImVec2(transitionStartX, targetTop),
                    ImVec2(timeToX(targetEnd), targetTop + laneHeight),
                    laneColor);
                drawList->AddRectFilled(
                    ImVec2(transitionStartX, axisY),
                    ImVec2(blendEndX, targetTop + laneHeight),
                    blendColor);

                const std::string sourceLabel = std::string("A  ") + AnimationController::GetAnimationStateName(fromAnimation);
                const std::string targetLabel = std::string("B  ") + AnimationController::GetAnimationStateName(toAnimation);
                drawList->AddText(ImVec2(canvasPosition.x, sourceTop + 2.0f), textColor, sourceLabel.c_str());
                drawList->AddText(ImVec2(canvasPosition.x, targetTop + 2.0f), textColor, targetLabel.c_str());
                if (transitionStartX > sourceLeft)
                {
                    drawList->AddRectFilled(
                        ImVec2(sourceLeft, sourceTop),
                        ImVec2(transitionStartX, sourceTop + laneHeight),
                        sourceColor);
                }
                drawList->AddTriangleFilled(
                    ImVec2(transitionStartX, sourceTop),
                    ImVec2(transitionStartX, sourceTop + laneHeight),
                    ImVec2(blendEndX, sourceTop + laneHeight),
                    sourceColor);
                drawList->AddTriangleFilled(
                    ImVec2(transitionStartX, targetTop),
                    ImVec2(blendEndX, targetTop),
                    ImVec2(blendEndX, targetTop + laneHeight),
                    targetColor);
                if (timeToX(targetEnd) > blendEndX)
                {
                    drawList->AddRectFilled(
                        ImVec2(blendEndX, targetTop),
                        ImVec2(timeToX(targetEnd), targetTop + laneHeight),
                        targetColor);
                }

                drawList->AddLine(
                    ImVec2(transitionStartX, axisY),
                    ImVec2(transitionStartX, targetTop + laneHeight),
                    markerColor,
                    2.0f);
                drawList->AddText(
                    ImVec2(std::min(transitionStartX + 4.0f, plotRight - 64.0f), axisY + 1.0f),
                    markerColor,
                    (settings.StartMode == AnimationTransitionStartMode::EarlyExit) ? "Exit" :
                    (settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd) ? "End - blend" : "Request");

                char sourceTime[24]{};
                char targetTime[32]{};
                if (isImmediate)
                {
                    std::snprintf(sourceTime, sizeof(sourceTime), "A playing...");
                    drawList->AddText(ImVec2(sourceLeft + 4.0f, canvasPosition.y), mutedColor, "Variable time");
                }
                else
                {
                    std::snprintf(sourceTime, sizeof(sourceTime), "%.2f s", sourceDuration);
                }
                std::snprintf(targetTime, sizeof(targetTime), "offset %.0f%%", settings.TargetStartClipRatio * 100.0f);
                drawList->AddText(ImVec2(sourceLeft + 4.0f, sourceTop + 2.0f), textColor, sourceTime);
                drawList->AddText(ImVec2(transitionStartX + 4.0f, targetTop + 2.0f), textColor, targetTime);
            }
        }
        ImGui::EndChild();
    }

    // 個別設定のない組み合わせで使う既定値。目標の開始位置は動作の再生範囲に従うため編集しない。
    bool DrawDefaults(LucianAnimationTransitions& draft)
    {
        if (!ImGui::CollapsingHeader("Defaults")) return false;

        ImGui::TextWrapped("Used by every pair without its own settings. Target start follows each action's playback start.");
        AnimationTransitionSettings settings = draft.GetDefaults();
        ImGui::PushID("Defaults");
        int mode = static_cast<int>(settings.StartMode);
        // Before Action End は全組み合わせへ及ぶと影響が大きいため、組み合わせごとにだけ選べる。
        bool isChanged = ImGui::Combo("Start Mode", &mode, "Immediate\0Early Exit Time\0");
        ImGui::SetItemTooltip("Before Action End can only be chosen per pair (Pair settings below).");
        settings.StartMode = static_cast<AnimationTransitionStartMode>(mode);
        ImGui::BeginDisabled(settings.StartMode != AnimationTransitionStartMode::EarlyExit);
        isChanged |= ImGui::SliderFloat("Exit Clip Ratio (0-1)", &settings.ExitClipRatio, 0.0f, 1.0f, "%.3f");
        ImGui::EndDisabled();
        isChanged |= ImGui::InputFloat("Blend Seconds", &settings.BlendSeconds, 0.01f, 0.05f, "%.3f");
        int curve = static_cast<int>(settings.Curve);
        isChanged |= ImGui::Combo("Blend Curve", &curve, "Linear\0SmoothStep\0");
        settings.Curve = static_cast<Animator::BlendCurve>(curve);
        isChanged |= ImGui::Checkbox("Preserve Current Pose", &settings.IsCurrentPosePreserved);
        ImGui::PopID();
        if (isChanged && !draft.SetDefaults(settings))
        {
            s_Editor.Message = "Invalid default values. Exit time must be 0 to 1; blend seconds must not be negative.";
            isChanged = false;
        }
        return isChanged;
    }

    bool DrawSettings(LucianCharacter& character, LucianAnimationTransitions& draft)
    {
        LucianAnimationController& animationController = character.GetAnimationController();
        ImGui::SeparatorText("Pair settings");
        ImGui::TextWrapped("Pairs without their own settings use Defaults. Early Exit Time starts the visual blend at a source clip ratio; Before Action End starts it Blend Seconds before the action ends (dashes). Both need the next action to be known. Action timing, movement and input gates keep their original rules.");
        SelectState("From State", s_Editor.From);
        SelectState("To State", s_Editor.To);
        if (s_Editor.From != s_Editor.To)
        {
            ImGui::TextDisabled((draft.Find(s_Editor.From, s_Editor.To)) ? "This pair has its own settings." : "This pair uses Defaults.");
        }
        AnimationTransitionSettings settings = animationController.GetTransitionSettings(s_Editor.From, s_Editor.To);
        ImGui::BeginDisabled(s_Editor.From == s_Editor.To);
        int mode = static_cast<int>(settings.StartMode);
        bool isChanged = ImGui::Combo("Start Mode", &mode, kStartModeNames);
        settings.StartMode = static_cast<AnimationTransitionStartMode>(mode);
        const bool isUsesExit = settings.StartMode == AnimationTransitionStartMode::EarlyExit;
        ImGui::BeginDisabled(!isUsesExit);
        isChanged |= ImGui::SliderFloat("Exit Clip Ratio (0-1)", &settings.ExitClipRatio, 0.0f, 1.0f, "%.3f");
        ImGui::EndDisabled();
        if (!isUsesExit)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("Not used");
        }
        if (settings.StartMode == AnimationTransitionStartMode::EarlyExit)
        {
            ImGui::TextWrapped("Early blend: starts at this source progress, once the next action is known. Input actions still need input. Save to keep this pair.");
        }
        if (isUsesExit)
        {
            ImGui::TextDisabled("Source exit: %.3f seconds", animationController.GetFullClipSeconds(s_Editor.From) * settings.ExitClipRatio);
        }
        else if (settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd)
        {
            ImGui::TextWrapped("Before action end: the early blend starts Blend Seconds before the source action ends, so it finishes exactly at the end. "
                "For actions whose length depends on input (dashes); a clip ratio cannot mark \"just before the end\". "
                "Exit Clip Ratio is not used. Actions with no fixed end (waiting for input) never start it early.");
        }
        else
        {
            ImGui::TextWrapped("Immediate: blend starts when the action requests a switch, at its end or on interruption. Blend Seconds still applies; 0 switches the pose instantly.");
        }
        float durationLimit = 0.0f;
        // 表示状態から動作や段階の上限時間を調べるのは、編集画面の説明だけに使う。収刀は A／B の収刀段階が持つ。
        const LucianActionSettingsSet& actionSettingsSet = character.GetActionSettings();
        const LucianActionPhaseSettings* phase = actionSettingsSet.FindAnimationPhase(s_Editor.From);
        if (phase)
        {
            durationLimit = phase->DurationSeconds;
        }
        // 終わりの時刻が決まらない来源（待機・走行など）では、この方式は一度も始まらない。
        if (settings.StartMode == AnimationTransitionStartMode::BeforeActionEnd && (!phase || !phase->IsTimed()))
        {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f),
                "Warning: %s has no fixed end, so Before Action End never starts the early blend.",
                LucianAnimationController::GetAnimationStateName(s_Editor.From));
        }
        // 上限時間と Exit Time の関係は、素材の再生位置で始める Early Exit Time のときだけ意味がある。
        if (isUsesExit && durationLimit > 0.0f)
        {
            ImGui::TextWrapped(
                "Action duration limit: %.3f s. Exit Time uses the full clip; choose a time before the action ends for an early blend.",
                durationLimit);
        }
        isChanged |= ImGui::InputFloat("Blend Seconds", &settings.BlendSeconds, 0.01f, 0.05f, "%.3f");
        isChanged |= ImGui::SliderFloat("Target Start Clip Ratio (0-1)", &settings.TargetStartClipRatio, 0.0f, 1.0f, "%.3f");
        ImGui::TextDisabled("Ignored when B is an action phase; actions start at their playback start.");
        const float duration = animationController.GetFullClipSeconds(s_Editor.To);
        float targetSeconds = duration * settings.TargetStartClipRatio;
        ImGui::BeginDisabled(duration <= 0.0f);
        if (ImGui::InputFloat("Target Start Seconds", &targetSeconds, 0.01f, 0.05f, "%.3f") && duration > 0.0f)
        {
            settings.TargetStartClipRatio = targetSeconds / duration;
            isChanged = true;
        }
        ImGui::EndDisabled();
        int curve = static_cast<int>(settings.Curve);
        isChanged |= ImGui::Combo("Blend Curve", &curve, "Linear\0SmoothStep\0");
        settings.Curve = static_cast<Animator::BlendCurve>(curve);
        isChanged |= ImGui::Checkbox("Preserve Current Pose", &settings.IsCurrentPosePreserved);
        if (isChanged && !draft.Set(s_Editor.From, s_Editor.To, settings))
        {
            s_Editor.Message = "Invalid values. Times must be finite; normalized positions must be between 0 and 1.";
            isChanged = false;
        }
        if (ImGui::Button("Reset This Pair"))
        {
            draft.Reset(s_Editor.From, s_Editor.To);
            isChanged = true;
        }
        ImGui::EndDisabled();
        settings = animationController.GetTransitionSettings(s_Editor.From, s_Editor.To);
        ImGui::SeparatorText("Transition Preview");
        DrawTimeline(animationController, s_Editor.From, s_Editor.To, settings);
        return isChanged;
    }

    void DrawPreview(LucianCharacter& character)
    {
        LucianAnimationController& animationController = character.GetAnimationController();
        ImGui::SeparatorText("Character Preview");
        ImGui::TextWrapped("Preview pauses this character's controls and movement. Stop Preview returns to idle.");
        ImGui::BeginDisabled(!character.IsAlive());
        if (ImGui::Button("Play From State"))
        {
            character.StartAnimationPreview(s_Editor.From);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!animationController.IsPreviewing() || animationController.GetAnimationState() != s_Editor.From || s_Editor.From == s_Editor.To);
        if (ImGui::Button("Start Blend To Target"))
        {
            animationController.TransitionTo(s_Editor.To);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Stop Preview"))
        {
            StopPreview(&character);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!animationController.IsPreviewing());
        float time = animationController.GetClipRatio();
        if (ImGui::SliderFloat("Preview Time (0-1)", &time, 0.0f, 1.0f, "%.3f"))
        {
            animationController.SeekPreview(time);
        }
        ImGui::EndDisabled();
        ImGui::Text("Playing: %s", LucianAnimationTransitions::GetAnimationStateName(animationController.GetAnimationState()));
        if (animationController.GetDisplayAnimationState() != animationController.GetAnimationState())
        {
            ImGui::Text(
                "Early display: %s (%.3f) | Action progress: %.3f",
                LucianAnimationTransitions::GetAnimationStateName(animationController.GetDisplayAnimationState()),
                animationController.GetDisplayClipRatio(),
                animationController.GetClipRatio());
        }
        if (const std::optional<LucianAnimationController::State> pending = animationController.GetPreviewPendingAnimation())
        {
            ImGui::Text("Waiting for exit time: %s", LucianAnimationTransitions::GetAnimationStateName(*pending));
        }
        if (animationController.IsTransitioning())
        {
            ImGui::Text("Blend from: %s", LucianAnimationTransitions::GetAnimationStateName(animationController.GetTransitionSource()));
            ImGui::ProgressBar(animationController.GetTransitionProgress());
        }
    }

    void DrawFileControls(SceneEditor& editor)
    {
        ImGui::SeparatorText("Shared transition settings");
        ImGui::TextWrapped("Shared by all Lucian instances. Saved to %s.", LucianAnimationTransitions::kDefaultPath);
        if (ImGui::Button("Save animation transitions"))
        {
            std::string error;
            s_Editor.Message = (editor.SaveAnimationSettings(error)) ? "Saved animation transitions." : error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload animation transitions"))
        {
            std::string error;
            s_Editor.Message = (editor.ReloadAnimationSettings(error)) ? "Loaded transition settings." : error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset All Pairs"))
        {
            LucianAnimationTransitions draft = editor.GetAnimationSettings();
            draft.ResetAll();
            editor.SetAnimationSettings(draft);
            s_Editor.Message = "All pairs now use Defaults. Save to keep this change.";
        }
        ImGui::TextUnformatted((editor.IsAnimationModified()) ? "Unsaved transition changes" : "Transitions saved");
        if (!s_Editor.Message.empty())
        {
            ImGui::TextWrapped("%s", s_Editor.Message.c_str());
        }
    }

}

void ImGui_LucianAnimationEditor::Open()
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Animation) = true;
    s_Editor.IsFocusRequested = true;
}

void ImGui_LucianAnimationEditor::Draw(std::uint64_t selectedObjectId, SceneEditor& editor, bool isVisible)
{
    if (s_Editor.Owner != selectedObjectId)
    {
        StopPreview(FindCharacter(s_Editor.Owner));
        s_Editor.Owner = selectedObjectId;
        s_Editor.Message.clear();
    }
    LucianCharacter* character = FindCharacter(selectedObjectId);
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Animation);
    if (!isVisible || !isOpen)
    {
        StopPreview(character);
        return;
    }
    if (s_Editor.IsFocusRequested)
    {
        ImGui::SetNextWindowFocus();
        s_Editor.IsFocusRequested = false;
    }
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Animation), &isOpen))
    {
        if (!character)
        {
            ImGui::TextWrapped("No Lucian in the running stage.");
            ImGui::End();
            return;
        }
        ImGui::Text("Lucian #%llu", static_cast<unsigned long long>(character->GetId()));
        if (ImGui::BeginTabBar("Character settings"))
        {
            if (ImGui::BeginTabItem("Actions"))
            {
                ImGui_LucianSettings::DrawActions(editor.GetCharacterSettingsEditor(), *character);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Animations"))
            {
                ImGui_LucianSettings::DrawAnimations(editor.GetCharacterSettingsEditor(), *character);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Transitions"))
            {
                LucianAnimationTransitions draft = editor.GetAnimationSettings();
                bool isChanged = DrawDefaults(draft);
                isChanged |= DrawSettings(*character, draft);
                if (isChanged)
                {
                    editor.SetAnimationSettings(draft);
                }
                DrawPreview(*character);
                DrawFileControls(editor);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Body"))
            {
                ImGui_LucianSettings::DrawBody(*character);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    if (!isOpen)
    {
        StopPreview(character);
    }
}
