#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>
#include <utility>

#include <imgui.h>

#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/ObjectManager.h"

#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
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
        // 次に描く分頁の切り替え要求。Keep なら利用者が最後に選んだ分頁のまま。
        ImGui_LucianAnimationEditor::Tab RequestedTab = ImGui_LucianAnimationEditor::Tab::Keep;
    };
    EditorState s_Editor;
    // AnimationTransitionStartMode の並び順。
    constexpr const char* kStartModeNames = "Immediate\0Before End\0";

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

    // 分頁の見出し。未保存なら * を付け、ID は ### 以降で固定して印の有無で分頁が切り替わらないようにする。
    bool BeginTab(const char* name, bool isModified, bool isRequested)
    {
        char label[96]{};
        std::snprintf(label, sizeof(label), "%s%s###%s", name, isModified ? " *" : "", name);
        return ImGui::BeginTabItem(label, nullptr, isRequested ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None);
    }

    // ----- Animation blends 分頁（DrawBlends の順） -----
    // 先行表示の基準になる A の Phase。同じ素材を複数の Phase が使う場合（溜め → 本体）は、終わりが決まる方を使う。
    const LucianActionPhaseSettings* FindTimedPhase(const LucianActionSettingsSet& actionSettingsSet, State animationState)
    {
        for (const LucianActionTable::ActionSettingsEntry& row : LucianActionTable::kActionSettings)
        {
            for (const LucianActionPhaseSettings& phase : (actionSettingsSet.*row.Settings).Phases)
            {
                if (phase.Animation == animationState && (phase.IsTimed() || phase.End == LucianPhaseEnd::TimeAndStop))
                {
                    return &phase;
                }
            }
        }
        return nullptr;
    }

    // A の Phase の長さ（ゲーム時間の秒）。終わりが決まらない Phase は nullopt。回避は最長の長さ。
    std::optional<float> GetSourcePhaseSeconds(const LucianCharacter& character, State animationState)
    {
        const LucianActionPhaseSettings* phase = FindTimedPhase(character.GetActionSettings(), animationState);
        const std::shared_ptr<const AnimationClip> clip = character.GetAnimationController().GetClip(animationState);
        if (!phase || !clip || clip->TicksPerSecond <= 0.0) return std::nullopt;

        return phase->GetFixedEndSeconds(static_cast<float>(clip->Duration / clip->TicksPerSecond));
    }

    void DrawFileControls(SceneEditor& editor)
    {
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw(
            "Transitions", "all Lucian", LucianAnimationTransitions::kDefaultPath, editor.IsAnimationModified());
        if (action == ImGui_SettingsBar::Action::Save)
        {
            std::string error;
            s_Editor.Message = editor.SaveAnimationSettings(error) ? "Saved animation transitions." : error;
        }
        else if (action == ImGui_SettingsBar::Action::Reload)
        {
            std::string error;
            s_Editor.Message = editor.ReloadAnimationSettings(error) ? "Loaded transition settings." : error;
        }
        ImGui::TextDisabled("Changes apply immediately.");
        if (!s_Editor.Message.empty())
        {
            ImGui::TextWrapped("%s", s_Editor.Message.c_str());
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
        const AnimationTransitionSettings& settings,
        std::optional<float> sourcePhaseSeconds)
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
                const float targetDuration = std::max(animationController.GetFullClipSeconds(toAnimation), 0.001f);
                // Before End は A の Phase の長さから始点が決まる。Immediate（と終わりが決まらない A）は要求の時点で始まり、A の長さは決まらない。
                const bool isImmediate = settings.StartMode != AnimationTransitionStartMode::BeforeEnd || !sourcePhaseSeconds;
                const float phaseEnd = isImmediate ? 0.0f : *sourcePhaseSeconds;
                const float transitionStart = isImmediate ? 0.0f : std::max(phaseEnd - settings.EarlySeconds, 0.0f);
                const float targetOffset = targetDuration * settings.TargetStartClipRatio;
                const float blendEnd = transitionStart + settings.BlendSeconds;
                const float sourceEnd = isImmediate ? blendEnd : std::max(phaseEnd, blendEnd);
                const float targetEnd = transitionStart + std::max(targetDuration - targetOffset, settings.BlendSeconds);
                const float timelineDuration = std::max({sourceEnd, targetEnd, 0.1f});

                const char* startDescription = "Immediate: 0 s = switch request (end or interrupt)";
                char startBuffer[64]{};
                if (!isImmediate)
                {
                    std::snprintf(startBuffer, sizeof(startBuffer), "Before end: %.2f s before the phase ends", settings.EarlySeconds);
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
                // A の枠は Phase の終わりまで。混合が終わりを越える分は、A の姿勢が消えていく表示だけで、Phase は延びない。
                drawList->AddRectFilled(
                    ImVec2(plotLeft, sourceTop),
                    ImVec2(timeToX(isImmediate ? sourceEnd : phaseEnd), sourceTop + laneHeight),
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
                const auto drawSourceFade = [&](ImU32 color)
                {
                    drawList->AddTriangleFilled(
                        ImVec2(transitionStartX, sourceTop),
                        ImVec2(transitionStartX, sourceTop + laneHeight),
                        ImVec2(blendEndX, sourceTop + laneHeight),
                        color);
                };
                if (isImmediate)
                {
                    drawSourceFade(sourceColor);
                }
                else
                {
                    // Phase の終わりより後ろは薄く描く（表示だけ残る A の姿勢）。
                    const float phaseEndX = timeToX(phaseEnd);
                    drawSourceFade(colorWithAlpha(ImGuiCol_PlotHistogram, 0.30f));
                    drawList->PushClipRect(ImVec2(plotLeft, sourceTop), ImVec2(phaseEndX, sourceTop + laneHeight), true);
                    drawSourceFade(sourceColor);
                    drawList->PopClipRect();
                    if (blendEndX > phaseEndX + 4.0f)
                    {
                        drawList->AddText(ImVec2(phaseEndX + 4.0f, sourceTop + 2.0f), mutedColor, "fade-out (display only)");
                    }
                }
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
                const char* startLabel = isImmediate ? "Request" : "Early start";
                // 終わりの線と重なるときは、始点の名前を線の左へ出す。
                const float startLabelX = (!isImmediate && timeToX(phaseEnd) - transitionStartX < 72.0f) ?
                    transitionStartX - ImGui::CalcTextSize(startLabel).x - 4.0f : std::min(transitionStartX + 4.0f, plotRight - 64.0f);
                drawList->AddText(ImVec2(startLabelX, axisY + 1.0f), markerColor, startLabel);
                // A の Phase の終わり（正式に B へ移る時点）。停止位置や再生速度を変えるとここが動き、始点も一緒に動く。
                if (!isImmediate)
                {
                    const float phaseEndX = timeToX(phaseEnd);
                    drawList->AddLine(ImVec2(phaseEndX, axisY), ImVec2(phaseEndX, targetTop + laneHeight), textColor, 2.0f);
                    drawList->AddText(ImVec2(std::min(phaseEndX + 4.0f, plotRight - 32.0f), axisY + 1.0f), textColor, "End");
                }

                char sourceTime[24]{};
                char targetTime[32]{};
                if (isImmediate)
                {
                    std::snprintf(sourceTime, sizeof(sourceTime), "A playing...");
                    drawList->AddText(ImVec2(sourceLeft + 4.0f, canvasPosition.y), mutedColor, "Variable time");
                }
                else
                {
                    std::snprintf(sourceTime, sizeof(sourceTime), "phase %.2f s", phaseEnd);
                }
                std::snprintf(targetTime, sizeof(targetTime), "offset %.0f%%", settings.TargetStartClipRatio * 100.0f);
                drawList->AddText(ImVec2(sourceLeft + 4.0f, sourceTop + 2.0f), textColor, sourceTime);
                drawList->AddText(ImVec2(transitionStartX + 4.0f, targetTop + 2.0f), textColor, targetTime);
            }
        }
        ImGui::EndChild();
    }

    void DrawPreview(LucianCharacter& character)
    {
        LucianAnimationController& animationController = character.GetAnimationController();
        ImGui::SeparatorText("Preview");
        ImGui::TextWrapped("Preview pauses this character's controls and movement. Stop preview returns to idle.");
        ImGui::BeginDisabled(!character.IsAlive());
        if (ImGui::Button("Play preview"))
        {
            character.StartAnimationPreview(s_Editor.From);
        }
        ImGui::SetItemTooltip("Play the source animation.");
        ImGui::SameLine();
        ImGui::BeginDisabled(!animationController.IsPreviewing() || animationController.GetAnimationState() != s_Editor.From || s_Editor.From == s_Editor.To);
        if (ImGui::Button("Start Blend To Target"))
        {
            animationController.TransitionTo(s_Editor.To);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Stop preview"))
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
        // 再生状態が変わっても下の設定欄が動かないよう、状態がない行にも表示を出す。
        if (animationController.GetDisplayAnimationState() != animationController.GetAnimationState())
        {
            ImGui::Text(
                "Early display: %s (%.3f) | Action progress: %.3f",
                LucianAnimationTransitions::GetAnimationStateName(animationController.GetDisplayAnimationState()),
                animationController.GetDisplayClipRatio(),
                animationController.GetClipRatio());
        }
        else
        {
            ImGui::TextDisabled("Early display: None");
        }
        if (const std::optional<LucianAnimationController::State> pending = animationController.GetPreviewPendingAnimation())
        {
            ImGui::Text("Waiting for early start: %s", LucianAnimationTransitions::GetAnimationStateName(*pending));
        }
        else
        {
            ImGui::TextDisabled("Early start: No animation queued");
        }
        if (animationController.IsTransitioning())
        {
            ImGui::Text("Blend from: %s", LucianAnimationTransitions::GetAnimationStateName(animationController.GetTransitionSource()));
            ImGui::ProgressBar(animationController.GetTransitionProgress());
        }
        else
        {
            ImGui::TextDisabled("Blend from: None");
            ImGui::ProgressBar(0.0f, ImVec2(-FLT_MIN, 0.0f), "");
        }
        const AnimationTransitionSettings settings = animationController.GetTransitionSettings(s_Editor.From, s_Editor.To);
        DrawTimeline(animationController, s_Editor.From, s_Editor.To, settings, GetSourcePhaseSeconds(character, s_Editor.From));
    }

    // 混合の曲線と、混合開始時の姿勢の扱い。既定値と組み合わせごとの設定で共用する。
    bool DrawBlendShape(AnimationTransitionSettings& settings)
    {
        int curve = static_cast<int>(settings.Curve);
        bool isChanged = ImGui::Combo("Blend Curve", &curve, "Linear\0SmoothStep\0");
        settings.Curve = static_cast<Animator::BlendCurve>(curve);
        isChanged |= ImGui::Checkbox("Preserve Current Pose", &settings.IsCurrentPosePreserved);
        return isChanged;
    }

    // 個別設定のない組み合わせで使う既定値。目標の開始位置は動作の再生範囲に従うため編集しない。
    bool DrawDefaults(LucianAnimationTransitions& draft)
    {
        if (!ImGui::CollapsingHeader("Defaults")) return false;

        ImGui::TextWrapped("Used by every pair without its own settings. Target start follows each action's playback start.");
        AnimationTransitionSettings settings = draft.GetDefaults();
        ImGui::PushID("Defaults");
        // Before End は全組み合わせへ及ぶと影響が大きいため、組み合わせごとにだけ選べる。
        ImGui::TextDisabled("Start Mode: Immediate (Before End can only be chosen per pair)");
        bool isChanged = ImGui::DragFloat("Blend Seconds", &settings.BlendSeconds, 0.005f, 0.0f, 2.0f, "%.3f s");
        isChanged |= DrawBlendShape(settings);
        ImGui::PopID();
        if (isChanged && !draft.SetDefaults(settings))
        {
            s_Editor.Message = "Invalid default values. Blend seconds must not be negative.";
            isChanged = false;
        }
        return isChanged;
    }

    bool DrawSettings(LucianCharacter& character, LucianAnimationTransitions& draft)
    {
        LucianAnimationController& animationController = character.GetAnimationController();
        ImGui::SeparatorText("Pair settings");
        ImGui::TextWrapped("Pairs without their own settings use Defaults. Before End starts the visual blend Early Seconds before the source phase ends, so it follows the phase's hold point, speed and duration. It needs the next action to be known. Action timing, movement and input gates keep their original rules.");
        if (s_Editor.From != s_Editor.To)
        {
            ImGui::TextDisabled((draft.Find(s_Editor.From, s_Editor.To)) ? "This pair has its own settings." : "This pair uses Defaults.");
        }
        AnimationTransitionSettings settings = animationController.GetTransitionSettings(s_Editor.From, s_Editor.To);
        ImGui::BeginDisabled(s_Editor.From == s_Editor.To);
        int mode = static_cast<int>(settings.StartMode);
        bool isChanged = ImGui::Combo("Start Mode", &mode, kStartModeNames);
        settings.StartMode = static_cast<AnimationTransitionStartMode>(mode);
        const bool isBeforeEnd = settings.StartMode == AnimationTransitionStartMode::BeforeEnd;
        const std::optional<float> sourcePhaseSeconds = GetSourcePhaseSeconds(character, s_Editor.From);
        // 拖曳の範囲は A の Phase の長さまで（それより長いと Phase の頭から混ざるだけ）。長さが決まらない A は 2 秒まで。手入力は制限しない。
        const float dragMaxSeconds = sourcePhaseSeconds.value_or(2.0f);
        ImGui::BeginDisabled(!isBeforeEnd);
        isChanged |= ImGui::DragFloat("Early Seconds", &settings.EarlySeconds, 0.005f, 0.0f, dragMaxSeconds, "%.3f s");
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("How many seconds before the source phase ends the early blend starts. Equal to Blend Seconds: the blend finishes exactly at the end.");
        if (!isBeforeEnd)
        {
            ImGui::TextWrapped("Immediate: blend starts when the action requests a switch, at its end or on interruption. Blend Seconds still applies; 0 switches the pose instantly.");
        }
        // 終わりの時刻が決まらない来源（待機・走行・溜めなど）では、この方式は一度も始まらない。
        else if (!sourcePhaseSeconds)
        {
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor,
                "Warning: %s has no fixed end, so Before End never starts the early blend.",
                LucianAnimationController::GetAnimationStateName(s_Editor.From));
        }
        else
        {
            ImGui::TextDisabled("Source phase: %.3f s. Early blend starts at %.3f s.",
                *sourcePhaseSeconds, std::max(*sourcePhaseSeconds - settings.EarlySeconds, 0.0f));
            if (settings.EarlySeconds > *sourcePhaseSeconds)
            {
                ImGui::TextColored(ImGui_SettingsBar::kWarningColor,
                    "Warning: Early Seconds is longer than the source phase, so the blend starts as soon as the next action is known.");
            }
        }
        isChanged |= ImGui::DragFloat("Blend Seconds", &settings.BlendSeconds, 0.005f, 0.0f, dragMaxSeconds, "%.3f s");
        constexpr const char* kTargetStartNote = "Ignored when B is an action phase; actions start at their playback start.";
        isChanged |= ImGui::SliderFloat("Target Start Clip Ratio (0-1)", &settings.TargetStartClipRatio, 0.0f, 1.0f, "%.3f");
        ImGui::SetItemTooltip("%s", kTargetStartNote);
        const float duration = animationController.GetFullClipSeconds(s_Editor.To);
        float targetSeconds = duration * settings.TargetStartClipRatio;
        ImGui::BeginDisabled(duration <= 0.0f);
        if (ImGui::DragFloat("Target Start Seconds", &targetSeconds, 0.005f, 0.0f, duration, "%.3f s") && duration > 0.0f)
        {
            settings.TargetStartClipRatio = targetSeconds / duration;
            isChanged = true;
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", kTargetStartNote);
        isChanged |= DrawBlendShape(settings);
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
        return isChanged;
    }

    // Animation blends 分頁。二つの状態の間の混合を選び、再生中の主役で確かめる。
    void DrawBlends(SceneEditor& editor, LucianCharacter& character)
    {
        DrawFileControls(editor);
        ImGui::Separator();
        ImGui::BeginChild("Transition settings");
        ImGui::SeparatorText("Transition pair");
        SelectState("From State", s_Editor.From);
        SelectState("To State", s_Editor.To);
        DrawPreview(character);

        LucianAnimationTransitions draft = editor.GetAnimationSettings();
        bool isChanged = DrawDefaults(draft);
        if (ImGui::Button("Reset All Pairs"))
        {
            draft.ResetAll();
            isChanged = true;
            s_Editor.Message = "All pairs now use Defaults. Save to keep this change.";
        }
        isChanged |= DrawSettings(character, draft);
        if (isChanged)
        {
            editor.SetAnimationSettings(draft);
        }
        ImGui::EndChild();
    }
}

void ImGui_LucianAnimationEditor::Open(Tab tab)
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Animation) = true;
    s_Editor.IsFocusRequested = true;
    if (tab != Tab::Keep)
    {
        s_Editor.RequestedTab = tab;
    }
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
    // タブとファイル操作を固定し、設定欄だけを子ウィンドウでスクロールする。
    constexpr ImGuiWindowFlags kWindowFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Animation), &isOpen, kWindowFlags))
    {
        if (character)
        {
            ImGui::Text("Lucian #%llu", static_cast<unsigned long long>(character->GetId()));
        }
        else
        {
            ImGui::TextDisabled("No Lucian in the running stage: only Combat and Appearance can be edited.");
        }
        // 要求された分頁は SetSelected で一度だけ選ぶ。
        const Tab requested = std::exchange(s_Editor.RequestedTab, Tab::Keep);
        const LucianSettingsEditor& settings = editor.GetCharacterSettingsEditor();
        if (ImGui::BeginTabBar("Character settings"))
        {
            // 設定ファイルだけを扱う分頁。主役がいなくても使える。
            if (BeginTab("Combat", ImGui_LucianSettings::IsCombatModified(), requested == Tab::Combat))
            {
                ImGui::BeginChild("Combat settings");
                ImGui_LucianSettings::DrawCombat(editor);
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginTab("Appearance", editor.IsLucianModified() || editor.IsDroneBulletCameraModified(), requested == Tab::Appearance))
            {
                ImGui::BeginChild("Appearance settings");
                ImGui_LucianSettings::DrawAppearance(editor);
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            // 以降は再生中の主役を使う分頁。
            const auto needsCharacter = []()
            {
                ImGui::TextWrapped("Needs a Lucian in the running stage (preview and live apply use it).");
            };
            if (BeginTab("Actions", settings.IsActionSettingsModified, false))
            {
                if (character) ImGui_LucianSettings::DrawActions(editor.GetCharacterSettingsEditor(), *character);
                else needsCharacter();
                ImGui::EndTabItem();
            }
            if (BeginTab("Animations", settings.IsAnimationDefinitionsModified, false))
            {
                if (character) ImGui_LucianSettings::DrawAnimations(editor.GetCharacterSettingsEditor(), *character);
                else needsCharacter();
                ImGui::EndTabItem();
            }
            if (BeginTab("Animation blends", editor.IsAnimationModified(), false))
            {
                if (character) DrawBlends(editor, *character);
                else needsCharacter();
                ImGui::EndTabItem();
            }
            if (BeginTab("Afterimage", ImGui_LucianSettings::IsAfterimageModified(), false))
            {
                if (character) ImGui_LucianSettings::DrawAfterimage(*character);
                else needsCharacter();
                ImGui::EndTabItem();
            }
            if (BeginTab("Sword Trail", ImGui_LucianSettings::IsSwordTrailModified(), false))
            {
                if (character) ImGui_LucianSettings::DrawSwordTrail(*character);
                else needsCharacter();
                ImGui::EndTabItem();
            }
            if (BeginTab("Secondary Motion", ImGui_LucianSettings::IsSecondaryMotionModified(), false))
            {
                if (character) ImGui_LucianSettings::DrawSecondaryMotion(*character);
                else needsCharacter();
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
