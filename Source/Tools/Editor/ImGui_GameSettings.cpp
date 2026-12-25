#include "Tools/Editor/ImGui_GameSettings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Camera/CameraManager.h"
#include "Camera/GameplayCameraSettingsLoader.h"
#include "Core/EnumTable.h"
#include "Core/Game.h"
#include "Core/HitStop.h"
#include "Core/HitStopSettingsLoader.h"
#include "Core/HitVibration.h"
#include "Core/HitVibrationSettingsLoader.h"
#include "Core/JustEvadeFeedback.h"
#include "Core/JustEvadeFeedbackSettingsLoader.h"
#include "Core/PlayerHitFeedback.h"
#include "Core/PlayerHitFeedbackSettingsLoader.h"
#include "Core/SwordKillFeedback.h"
#include "Core/SwordKillFeedbackSettingsLoader.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Passes/FootprintSettingsLoader.h"
#include "Scene/SceneFlow/SceneFlowLoader.h"
#include "Scene/SceneManager.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Tools/Editor/Character/ImGui_CombatSettings.h"
#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Debug/ImGui_CameraDebug.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"
#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"
#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"
#include "Tools/Editor/Scene/ImGui_AreaSettings.h"
#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"

using namespace DirectX::SimpleMath;

// ===== 細部（Draw が呼ぶ各頁。無名名前空間は使う前に置く） =====

namespace
{
    using BarAction = ImGui_SettingsBar::Action;
    using Page = ImGui_GameSettings::Page;
    using ImGui_SceneEditor::ObjectTypeName;

    // ----- 頁をまたぐ状態 -----
    Page s_Page = Page::None;
    bool s_IsFocusRequested = false;
    ImGuiTextFilter s_Filter;

    // Rendering 頁で開いて見せる外輪郭の種類。Types の添字、剣とドローンはその後ろ。無指定は -1。
    constexpr int kOutlineSword = static_cast<int>(kSceneObjectTypeCount);
    constexpr int kOutlineDrone = kOutlineSword + 1;
    int s_OutlineFocus = -1;

    // 遊戯カメラの共通設定は CameraManager が現在値を持つ。ここは未保存かどうかだけを覚える。
    bool s_IsGameplayCameraModified = false;
    bool s_IsHitStopModified = false;
    bool s_IsHitVibrationModified = false;
    bool s_IsTransitionModified = false;
    bool s_IsPlayerHitModified = false;
    bool s_IsSwordKillModified = false;
    bool s_IsJustEvadeModified = false;
    bool s_IsFootprintsModified = false;
    // 区域の鏡頭の頁で選んでいる profile。
    std::string s_AreaCamera;

    // 再生中の関卡の主役。殘影・剣の軌跡・副次モーションは主役の現在値を直接編集する。
    LucianCharacter* FindPlayer(Game& game)
    {
        return dynamic_cast<LucianCharacter*>(game.GetSceneDefinitionApplier().GetPlayer().get());
    }

    // 主役が要る頁。いなければ理由だけを出す。
    template <typename DrawPage>
    void WithPlayer(Game& game, DrawPage draw)
    {
        if (LucianCharacter* player = FindPlayer(game))
        {
            draw(*player);
            return;
        }
        ImGui::TextWrapped("Needs a Lucian in the running stage (these values are edited live on the player).");
    }

    // 剣で敵を倒した一撃の放射ぼかしと鏡頭の揺れ。斬痕と火花は粒子の頁の SwordKillHit で調整する。
    void DrawSwordKillFeedback(SceneEditor& editor)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("SwordKill", "Player sword kills", SwordKillFeedbackSettingsLoader::kPath, ImGui_SettingsBar::kLive, s_IsSwordKillModified);
        if (action == BarAction::Save && SwordKillFeedbackSettingsLoader::Save(SwordKillFeedback::Settings, message))
        {
            s_IsSwordKillModified = false;
        }
        if (action == BarAction::Reload && SwordKillFeedbackSettingsLoader::Load(SwordKillFeedback::Settings, message))
        {
            s_IsSwordKillModified = false;
            message = "Reloaded sword kill settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        SwordKillFeedbackSettings& settings = SwordKillFeedback::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Sword kill (slash and sparks: particle effect SwordKillHit)");
        isChanged |= ImGui::DragFloat("Radial blur time (sec)", &settings.BlurSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Radial blur strength", &settings.BlurStrength, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Swing shake (deg)", &settings.ShakeDegrees, 0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Camera shake along the sword swing as seen on screen.");
        isChanged |= ImGui::DragFloat("Swing shake time (sec)", &settings.ShakeSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Swing shake cycles", &settings.ShakeCycles, 0.1f, 0.0f, 20.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (isChanged)
        {
            s_IsSwordKillModified = true;
        }
    }

    // 精密回避の波紋とスロー中の放射ぼかし。スローの長さと速さは主役の設定が持つ。
    void DrawJustEvadeFeedback(SceneEditor& editor, Game& game)
    {
        ImGui::SeparatorText("Detection & slow motion");
        ImGui_LucianSettings::DrawCombat(editor, FindPlayer(game), ImGui_LucianSettings::CombatPage::JustEvade);
        ImGui::Spacing();
        ImGui::SeparatorText("Screen");
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("JustEvade", "Just evade screen effects", JustEvadeFeedbackSettingsLoader::kPath, ImGui_SettingsBar::kLive, s_IsJustEvadeModified);
        if (action == BarAction::Save && JustEvadeFeedbackSettingsLoader::Save(JustEvadeFeedback::Settings, message))
        {
            s_IsJustEvadeModified = false;
        }
        if (action == BarAction::Reload && JustEvadeFeedbackSettingsLoader::Load(JustEvadeFeedback::Settings, message))
        {
            s_IsJustEvadeModified = false;
            message = "Reloaded just evade settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        JustEvadeFeedbackSettings& settings = JustEvadeFeedback::Settings;
        bool isChanged = false;
        isChanged |= ImGui::DragFloat("Slow motion radial blur", &settings.BlurStrength, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple strength", &settings.RippleStrength, 0.001f, 0.0f, 0.2f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple radius", &settings.RippleRadius, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Final radius as a ratio of the screen height.");
        isChanged |= ImGui::DragFloat("Ripple time (sec)", &settings.RippleSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (isChanged)
        {
            s_IsJustEvadeModified = true;
        }
        ImGui::Spacing();
        ImGui::SeparatorText("Afterimage");
        ImGui::TextDisabled("Started by the Afterimage event of an action (currently only JustEvade).");
        WithPlayer(game, [](LucianCharacter& player) { ImGui_LucianSettings::DrawAfterimage(player); });
    }

    // 主役の被弾の反応（画面の乱れ・HUD の揺れ・倒れた後の停止）。無敵の長さは主役の設定が持つ。
    void DrawPlayerHitFeedback(SceneEditor& editor, Game& game)
    {
        ImGui::SeparatorText("Invincibility");
        ImGui_LucianSettings::DrawCombat(editor, FindPlayer(game), ImGui_LucianSettings::CombatPage::HitInvincibility);
        ImGui::Spacing();
        ImGui::SeparatorText("Screen");
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("PlayerHit", "Player when hit or defeated", PlayerHitFeedbackSettingsLoader::kPath, ImGui_SettingsBar::kLive, s_IsPlayerHitModified);
        if (action == BarAction::Save && PlayerHitFeedbackSettingsLoader::Save(PlayerHitFeedback::Settings, message))
        {
            s_IsPlayerHitModified = false;
        }
        if (action == BarAction::Reload && PlayerHitFeedbackSettingsLoader::Load(PlayerHitFeedback::Settings, message))
        {
            s_IsPlayerHitModified = false;
            message = "Reloaded player hit settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        PlayerHitFeedbackSettings& settings = PlayerHitFeedback::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Player hit (medium / heavy)");
        isChanged |= ImGui::DragFloat("Effect time (sec)", &settings.EffectSeconds, 0.01f, 0.05f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Screen glitch and HUD shake length. Match the hit sound (0.7 sec).");
        isChanged |= ImGui::DragFloat("Tear amount", &settings.TearStrength, 0.001f, 0.0f, 0.3f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Color split", &settings.RgbSplit, 0.0005f, 0.0f, 0.05f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("HUD shake (px)", &settings.HudShakePixels, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Light hit HUD shake (px)", &settings.LightHudShakePixels, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SeparatorText("Player defeated");
        isChanged |= ImGui::DragFloat("Freeze time (sec)", &settings.DeathStopSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Dolly zoom FOV scale", &settings.DeathFieldOfViewScale, 0.01f, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Field of view at the end of the freeze. The camera pulls back so the player keeps the same size.");
        if (isChanged)
        {
            s_IsPlayerHitModified = true;
        }
    }

    // ----- 右の頁（一覧の並び順） -----
    void DrawHitStop(SceneEditor& editor)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("HitStop", "All attacks", HitStopSettingsLoader::kPath, ImGui_SettingsBar::kLive, s_IsHitStopModified);
        if (action == BarAction::Save && HitStopSettingsLoader::Save(HitStop::Settings, message))
        {
            s_IsHitStopModified = false;
        }
        if (action == BarAction::Reload && HitStopSettingsLoader::Load(HitStop::Settings, message))
        {
            s_IsHitStopModified = false;
            message = "Reloaded hit stop settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        HitStopSettings& settings = HitStop::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Freeze time by hit strength");
        isChanged |= ImGui::DragFloat("Light hit stop time (sec)", &settings.LightHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Medium hit stop time (sec)", &settings.MediumHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Heavy hit stop time (sec)", &settings.HeavyHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Enemy kill hit stop time (sec)", &settings.KillHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Used when a hit defeats an enemy, if longer than the normal stop.");
        ImGui::SeparatorText("When to stop");
        isChanged |= ImGui::Checkbox("When player hits enemy", &settings.IsEnemyHitEnabled);
        isChanged |= ImGui::Checkbox("When player is hit", &settings.IsPlayerHitEnabled);
        if (isChanged)
        {
            s_IsHitStopModified = true;
        }
    }

    // 命中時のゲームパッドの振動。最後に使った装置がゲームパッドの時だけ鳴る。
    void DrawHitVibration(SceneEditor& editor)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("HitVibration", "All attacks", HitVibrationSettingsLoader::kPath, ImGui_SettingsBar::kLive, s_IsHitVibrationModified);
        if (action == BarAction::Save && HitVibrationSettingsLoader::Save(HitVibration::Settings, message))
        {
            s_IsHitVibrationModified = false;
        }
        if (action == BarAction::Reload && HitVibrationSettingsLoader::Load(HitVibration::Settings, message))
        {
            s_IsHitVibrationModified = false;
            message = "Reloaded hit vibration settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        ImGui::TextWrapped("Vibrates the gamepad when an attack lands. Silent while playing with keyboard and mouse.");
        bool isChanged = false;
        const auto drawProfile = [&isChanged](const char* label, HitVibrationSettings::Profile& profile)
        {
            if (!ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) return;

            isChanged |= ImGui::SliderFloat("Heavy rumble", &profile.LowFrequency, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Low frequency motor. A deep thump.");
            isChanged |= ImGui::SliderFloat("Sharp buzz", &profile.HighFrequency, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("High frequency motor. A quick, light tick.");
            isChanged |= ImGui::DragFloat("Time (sec)", &profile.Seconds, 0.005f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TreePop();
        };
        HitVibrationSettings& settings = HitVibration::Settings;
        drawProfile("Light hit (given or taken)", settings.Light);
        drawProfile("Medium hit", settings.Medium);
        drawProfile("Heavy hit", settings.Heavy);
        drawProfile("Enemy kill", settings.Kill);
        drawProfile("Player hit (medium / heavy)", settings.PlayerHit);
        if (isChanged)
        {
            s_IsHitVibrationModified = true;
        }
    }

    // 場面を切り替える時の暗転。値は SceneManager が持ち、次の切り替えから使う。
    void DrawSceneTransition(SceneEditor& editor)
    {
        const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
        if (!scenes) return;
        std::string message;
        SceneTransitionSettings settings = scenes->GetTransitionSettings();
        const BarAction action = ImGui_SettingsBar::Draw("SceneTransition", "Every scene change (stages, title, result)", SceneFlowLoader::kPath,
            "The next scene change. Save writes the file.", s_IsTransitionModified);
        if (action == BarAction::Save && SceneFlowLoader::SaveTransition(settings, message))
        {
            s_IsTransitionModified = false;
        }
        SceneFlowData loaded;
        if (action == BarAction::Reload && SceneFlowLoader::Load(loaded, message))
        {
            scenes->SetTransitionSettings(loaded.Transition);
            s_IsTransitionModified = false;
            message = "Reloaded scene transition settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        bool isChanged = false;
        isChanged |= ImGui::DragFloat("Fade to black (sec)", &settings.FadeOutSeconds, 0.01f, 0.05f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How long the old scene takes to go black.");
        isChanged |= ImGui::DragFloat("Fade from black (sec)", &settings.FadeInSeconds, 0.01f, 0.05f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How long the new scene takes to appear. The loading screen uses the same times.");
        if (isChanged)
        {
            scenes->SetTransitionSettings(settings);
            s_IsTransitionModified = true;
        }
    }

    // 受撃の揺れ、遮蔽の淡化、自動旋回の頁。どれも gameplay_camera.json に入るので、Save はまとめて書く。
    // 値は即時に反映する。
    void DrawGameplayCamera(SceneEditor& editor, Game& game, Page page)
    {
        const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
        if (!cameras)
        {
            ImGui::TextDisabled("Camera is unavailable.");
            return;
        }
        GameplayCameraSettings settings = cameras->GetGameplayCameraSettings();
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("GameplayCamera", "All stages", "assets/settings/gameplay_camera.json", ImGui_SettingsBar::kLive, s_IsGameplayCameraModified);
        if (action == BarAction::Save && GameplayCameraSettingsLoader::Save(settings, message))
        {
            s_IsGameplayCameraModified = false;
        }
        if (action == BarAction::Reload)
        {
            GameplayCameraSettings loaded;
            if (GameplayCameraSettingsLoader::Load(loaded, message))
            {
                cameras->SetGameplayCameraSettings(loaded);
                s_IsGameplayCameraModified = false;
                message = "Reloaded gameplay camera settings.";
            }
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        ImGui::TextDisabled("%s", game.GetGameplayCameraSettingsMessage().c_str());
        ImGui::TextDisabled("Saves hit camera shake, occlusion fade and auto turn together (same file).");
        bool isChanged = false;
        bool isMediumTest = false;
        bool isHeavyTest = false;
        if (page == Page::HitCameraShake)
        {
            ImGui::TextWrapped("Shakes the camera when an attack lands, by hit strength.");
            const auto drawShake = [&isChanged](const char* label, CameraShakeSettings::Profile& profile)
            {
                if (!ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) return false;

                isChanged |= ImGui::DragFloat("Amplitude (deg)", &profile.AmplitudeDegrees, 0.01f, 0.0f, 45.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                isChanged |= ImGui::DragFloat("Duration (sec)", &profile.DurationSeconds, 0.005f, 0.0f, 5.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                isChanged |= ImGui::DragFloat("Cycles", &profile.Cycles, 0.05f, 0.1f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                const bool isTest = ImGui::Button("Test");
                ImGui::SetItemTooltip("Plays this shake once on the gameplay camera.");
                ImGui::TreePop();
                return isTest;
            };
            isMediumTest = drawShake("Medium hit", settings.HitShake.Medium);
            isHeavyTest = drawShake("Heavy hit", settings.HitShake.Heavy);
        }
        else if (page == Page::CameraAutoTurn)
        {
            ImGui::TextWrapped("Turns the camera behind the direction the player is actually moving. "
                "Off while locked on, in fixed-angle areas and in cutscenes.");
            isChanged |= ImGui::DragFloat("Turn speed (deg/sec)", &settings.AutoTurn.YawSpeedDegrees, 0.5f, 0.0f, 360.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Speed when moving straight sideways. It slows down as the camera gets behind the player.");
            isChanged |= ImGui::DragFloat("Resume delay (sec)", &settings.AutoTurn.ResumeDelaySeconds, 0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("How long to keep the view after the player turns the camera by hand.");
            isChanged |= ImGui::DragFloat("Manual look: mouse (deg)", &settings.AutoTurn.ManualMouseDegrees, 0.1f, 0.0f, 45.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Mouse turns smaller than this do not interrupt auto turn. Raise it if auto turn stops by accident.");
            isChanged |= ImGui::SliderFloat("Manual look: stick", &settings.AutoTurn.ManualStickAmount, 0.05f, 0.95f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Right stick tilt smaller than this does not interrupt auto turn. 1 is fully tilted.");
            const int playerPercent = static_cast<int>(std::lround(game.GetPreferences().GetCurrent().AutoTurnSpeed * 100.0f));
            ImGui::TextDisabled("Pause menu setting: %d%% (multiplies the turn speed; 0%% turns it off)", playerPercent);
        }
        else
        {
            ImGui::TextWrapped("When an object blocks the view of the player, it turns see-through. "
                "Which objects do this is set per object (Camera interaction on the object page); this page sets how it looks.");
            struct GroupLabel
            {
                CameraOcclusionGroup Group;
                const char* Label;
            };
            static constexpr GroupLabel kGroupLabels[] =
            {
                {CameraOcclusionGroup::Ground, "Ground (heightmap terrain)"},
                {CameraOcclusionGroup::Terrain, "Terrain objects (platform / ramp / cylinder / building)"},
                {CameraOcclusionGroup::Enemy, "Enemies"},
            };
            static_assert(std::size(kGroupLabels) == static_cast<std::size_t>(CameraOcclusionGroup::Count), "kGroupLabels must list every CameraOcclusionGroup.");
            static_assert(EnumTable::HasUniqueValues(kGroupLabels, &GroupLabel::Group), "kGroupLabels must not repeat a CameraOcclusionGroup.");
            for (const auto& [group, label] : kGroupLabels)
            {
                CameraOcclusionSettings::Profile& profile = settings.Occlusion.Get(group);
                if (!ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) continue;

                isChanged |= ImGui::SliderFloat("Opacity when occluding", &profile.Opacity, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How see-through a blocking object becomes. 0 is invisible, 1 does not fade.");
                isChanged |= ImGui::DragFloat("Fade rate (/sec)", &profile.FadeRatePerSecond, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How fast it fades out once it blocks the view. Higher is quicker.");
                isChanged |= ImGui::DragFloat("Restore rate (/sec)", &profile.RestoreRatePerSecond, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How fast it becomes solid again once it no longer blocks the view.");
                ImGui::TreePop();
            }
        }
        if (isChanged)
        {
            cameras->SetGameplayCameraSettings(settings);
            s_IsGameplayCameraModified = true;
        }
        if (isMediumTest || isHeavyTest)
        {
            cameras->RequestShake((isHeavyTest) ? HitStrength::Heavy : HitStrength::Medium);
        }
    }

    // 区域の鏡頭（関卡ファイル）。関卡の区域が使う profile を選んで編集する。保存は関卡ファイルの保存。
    void DrawAreaCameras(SceneEditor& editor)
    {
        if (!editor.HasDefinition())
        {
            ImGui::TextDisabled("Open a stage from Scene Contents to edit its area cameras.");
            return;
        }
        ImGui::BeginDisabled(editor.GetSourcePath().empty() || !editor.IsModified());
        if (ImGui::Button("Save stage"))
        {
            editor.RequestSave(editor.GetSourcePath());
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Saves the whole stage file (objects, areas, cameras, lighting). A new stage is saved with Save as in Scene Contents.");
        ImGui::SameLine();
        if (editor.IsModified()) ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "* Unsaved");
        else ImGui::TextDisabled("Saved");
        ImGui_SettingsBar::DrawInfo(editor.GetSourcePath().empty() ? "New stage (use Save as in Scene Contents)" : editor.GetSourcePath().c_str(),
            "This stage", "Live. Save stage writes the stage file.");
        ImGui::TextWrapped("The normal camera in each part of the stage: mode, field of view, angle, distance and turning. "
            "Each area picks one of these on its Area page; areas without a choice use the stage default. The lock-on camera is separate.");

        SceneDefinition definition = editor.GetDefinition();
        if (definition.CameraProfiles.empty())
        {
            ImGui::TextDisabled("This stage has no camera profiles.");
            return;
        }
        if (!definition.CameraProfiles.contains(s_AreaCamera))
        {
            s_AreaCamera = definition.CameraProfiles.contains(definition.DefaultCameraProfileId)
                ? definition.DefaultCameraProfileId : definition.CameraProfiles.begin()->first;
        }
        ImGui::SeparatorText("Cameras");
        for (const auto& [id, settings] : definition.CameraProfiles)
        {
            (void)settings;
            std::string users;
            for (const StageAreaDefinition& area : definition.StageAreas)
            {
                const std::string& used = area.CameraProfileId.empty() ? definition.DefaultCameraProfileId : area.CameraProfileId;
                if (used == id) users += (users.empty() ? "" : ", ") + area.Id;
            }
            const std::string label = id + (id == definition.DefaultCameraProfileId ? "  (stage default)" : "") + "###" + id;
            if (ImGui::Selectable(label.c_str(), id == s_AreaCamera))
            {
                s_AreaCamera = id;
            }
            ImGui::SetItemTooltip("Used by areas: %s", users.empty() ? "(none)" : users.c_str());
        }

        ImGui::SeparatorText(("Camera: " + s_AreaCamera).c_str());
        AreaCameraSettings& camera = definition.CameraProfiles.at(s_AreaCamera);
        ImGui::PushID(s_AreaCamera.c_str());
        bool isChanged = ImGui_AreaSettings::DrawCamera(camera);
        if (ImGui::Button("Reset camera settings"))
        {
            camera = AreaCameraSettings{};
            isChanged = true;
        }
        ImGui::PopID();
        if (isChanged)
        {
            std::string error;
            editor.SetDefinition(definition, true, error);
            editor.SetMessage(error);
        }
    }

    bool DrawOutlineNode(const char* label, OutlineSettings& outline, int index)
    {
        const bool isFocused = s_OutlineFocus == index;
        if (isFocused)
        {
            ImGui::SetNextItemOpen(true);
        }
        if (!ImGui::TreeNode(label)) return false;

        if (isFocused)
        {
            ImGui::SetScrollHereY(0.0f);
        }
        const bool isChanged = ImGui_ModelAppearance::DrawOutline(outline);
        ImGui::TreePop();
        return isChanged;
    }

    // 陰影・後処理の頁か、外輪郭の頁（isOutlines）。どちらも rendering.json なので Save は両方をまとめて書く。
    void DrawRendering(SceneEditor& editor, Game& game, bool isOutlines)
    {
        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (!renderer)
        {
            ImGui::TextDisabled("Renderer is unavailable.");
            return;
        }
        std::string message;
        // 陰影、後処理、外輪郭は同じファイル。保存と再読込を一つにまとめる。
        const BarAction action = ImGui_SettingsBar::Draw("Rendering", "All stages", "assets/settings/rendering.json", ImGui_SettingsBar::kLive,
            editor.IsRenderingModified() || editor.IsOutlineModified());
        static std::string s_FileMessage;
        if (action == BarAction::Save)
        {
            if (editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), s_FileMessage))
            {
                s_FileMessage = "Saved rendering settings.";
            }
        }
        else if (action == BarAction::Reload)
        {
            if (editor.ReloadRenderingSettings(game, s_FileMessage))
            {
                s_FileMessage = "Reloaded rendering settings.";
            }
        }
        if (!s_FileMessage.empty())
        {
            ImGui::TextWrapped("%s", s_FileMessage.c_str());
        }
        ImGui::TextDisabled("Saves shadows, post-processing and outlines together (same file).");
        if (!isOutlines)
        {
            ImGui::SeparatorText("Shadow");
            if (ImGui_ShadowSettings::Draw(game.GetShadowMapPass(), *renderer, message))
            {
                editor.MarkRenderingModified();
            }
            if (ImGui_PostProcessSettings::Draw(game.GetPostProcessPipeline()))
            {
                editor.MarkRenderingModified();
            }
            if (!message.empty())
            {
                editor.SetMessage(message);
            }
            return;
        }
        ImGui::TextDisabled("One outline per object type; every object of that type shares it.");
        if (!editor.EnsureOutlineSettingsLoaded(message))
        {
            editor.SetMessage(message);
            return;
        }
        ImGui::PushID("Outlines");
        ObjectOutlineSettings outlines = editor.GetOutlineSettings();
        bool isOutlineChanged = false;
        for (SceneObjectType type : ImGui_SceneEditor::kObjectTypeOrder)
        {
            isOutlineChanged |= DrawOutlineNode(ObjectTypeName(type), outlines.Get(type), static_cast<int>(type));
        }
        isOutlineChanged |= DrawOutlineNode("Player sword", outlines.LucianSword, kOutlineSword);
        isOutlineChanged |= DrawOutlineNode("Player drone", outlines.LucianDrone, kOutlineDrone);
        ImGui::PopID();
        // 外輪郭を開いて見せるのは、この頁が実際に描かれたときだけ。
        s_OutlineFocus = -1;
        if (isOutlineChanged)
        {
            editor.SetOutlineSettings(outlines);
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
    }

    void DrawFootprintTextures(const FootprintMap& map)
    {
        ImGui::SeparatorText("Footprint textures");
        const unsigned int updateCount = map.GetDebugUpdateCount();
        if (updateCount == 0)
        {
            ImGui::TextDisabled("Open a sand stage to see the footprint textures.");
            return;
        }

        const int current = map.GetDebugCurrentIndex();
        const int previous = 1 - current;
        constexpr char kTextureNames[] = "AB";
        const float availableWidth = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x;
        const float width = std::clamp(availableWidth * 0.5f - 2.0f, 1.0f, 256.0f);
        constexpr ImVec4 kActiveBorder(1.0f, 0.25f, 1.0f, 1.0f);
        constexpr ImVec4 kInactiveBorder(0.55f, 0.55f, 0.55f, 1.0f);
        for (int index = 0; index < 2; ++index)
        {
            if (index != 0)
            {
                ImGui::SameLine();
            }
            ImGui::BeginGroup();
            const bool isLatest = index == current;
            ImGui::Text("%c  %s", kTextureNames[index], isLatest ? "Latest" : "Previous");
            ID3D11ShaderResourceView* texture = map.GetDebugTexture(index);
            if (texture)
            {
                const ImVec4& border = isLatest ? kActiveBorder : kInactiveBorder;
                ImGui::Image(texture, {width, width}, {0.0f, 0.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, border);
            }
            ImGui::EndGroup();
        }
        if (updateCount > 1)
        {
            ImGui::Text("Update %u: %c -> %c", updateCount - 1, kTextureNames[current], kTextureNames[previous]);
        }
        ImGui::Text("Update %u: %c -> %c", updateCount, kTextureNames[previous], kTextureNames[current]);
        ImGui::TextDisabled("Red: dents   Green: rims");
    }

    // 足跡の凹みの見た目。全ステージ共通で assets/settings/footprints.json に保存する。
    void DrawFootprints(SceneEditor& editor, Game& game)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("Footprints", "All sand stages", "assets/settings/footprints.json", ImGui_SettingsBar::kLive, s_IsFootprintsModified);
        if (action == BarAction::Save && FootprintSettingsLoader::SaveLook(game.GetFootprintSettings(), message))
        {
            s_IsFootprintsModified = false;
        }
        if (action == BarAction::Reload)
        {
            FootprintSettings reloaded;
            if (FootprintSettingsLoader::Load(reloaded, message))
            {
                game.SetFootprintSettings(reloaded);
                s_IsFootprintsModified = false;
                message = "Reloaded footprint settings.";
            }
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        FootprintSettings settings = game.GetFootprintSettings();
        if (!settings.IsEnabled)
        {
            ImGui::TextWrapped("footprints.json failed to load, so footprints are off. Fix the file and press Reload.");
            return;
        }
        ImGui::TextWrapped("Whether a stage shows footprints is set per stage (Stage settings > Sand terrain).");
        ImGui::SeparatorText("Strength");
        bool isChanged = false;
        // 範囲は FootprintSettingsLoader の検証と同じ。
        isChanged |= ImGui::SliderFloat("Dent depth", &settings.Depth, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの深さ。大きいほど陰影が濃くなります。上げすぎると斜めから見た時に段の模様が出ます。");
        isChanged |= ImGui::SliderFloat("Rim height", &settings.RimHeight, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの周りの盛り上がりの高さ。");
        isChanged |= ImGui::SliderFloat("Dent darken", &settings.Darken, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの底を暗くする割合。0 は暗くしない。");
        for (const auto& [label, step] : {std::pair{"Player size", &settings.Player}, std::pair{"Enemy size", &settings.Enemy}})
        {
            ImGui::SeparatorText(label);
            ImGui::PushID(label);
            isChanged |= ImGui::SliderFloat("Step radius", &step->Radius, 0.02f, 2.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::SetItemTooltip("歩きの足跡の半径。");
            isChanged |= ImGui::SliderFloat("Slide radius", &step->SlideRadius, 0.02f, 2.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::SetItemTooltip("衝刺やノックバックで残る溝の半径。");
            isChanged |= ImGui::SliderFloat("Landing scale", &step->LandingScale, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("着地の足跡は Step radius のこの倍率。0 は残さない。");
            ImGui::PopID();
        }
        if (isChanged)
        {
            game.SetFootprintSettings(settings);
            s_IsFootprintsModified = true;
        }
        DrawFootprintTextures(game.GetFootprintMap());
    }

    bool DrawDisplayChoice(const char* label, const char* current, int& value, int maximum)
    {
        ImGui::PushID(label);
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::BeginDisabled(value <= 0);
        const bool isPreviousPressed = ImGui::ArrowButton("previous", ImGuiDir_Left);
        const bool isPreviousFocused = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextUnformatted(current);
        ImGui::SameLine();
        ImGui::BeginDisabled(value >= maximum);
        const bool isNextPressed = ImGui::ArrowButton("next", ImGuiDir_Right);
        const bool isNextFocused = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        const bool isFocused = isPreviousFocused || isNextFocused;
        const bool isLeft = isPreviousPressed || (isFocused && ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
        const bool isRight = isNextPressed || (isFocused && ImGui::IsKeyPressed(ImGuiKey_RightArrow));
        ImGui::PopID();
        if (isLeft && value > 0)
        {
            --value;
            return true;
        }
        if (isRight && value < maximum)
        {
            ++value;
            return true;
        }
        return false;
    }

    // この PC の表示設定。遊戯の一時停止メニューと同じ値で、変えるとすぐ反映・保存される。
    void DrawLocalDisplay(Game& game)
    {
        ImGui_SettingsBar::DrawInfo("config/player_preferences.json", "This PC only (same as the pause menu)", ImGui_SettingsBar::kSavedImmediately);
        PlayerPreferencesController& preferences = game.GetPreferences();
        PlayerPreferencesData display = preferences.GetCurrent();
        const char* modes[] = {"Windowed", "Borderless"};
        bool isDisplayChanged = DrawDisplayChoice("Window mode", modes[display.WindowMode], display.WindowMode, 1);
        char resolutionLabel[16]{};
        std::snprintf(resolutionLabel, sizeof(resolutionLabel), "%dp", PlayerPreferences::kResolutionHeights[display.Resolution]);
        isDisplayChanged |= DrawDisplayChoice("Resolution", resolutionLabel, display.Resolution, preferences.GetMaxResolution());
        if (isDisplayChanged)
        {
            preferences.RequestDisplaySettings(display);
        }
        if (const std::optional<UiTextId> message = preferences.GetDisplaySettingsMessage())
        {
            ImGui::TextUnformatted(*message == UiTextId::PauseMessageDisplayRestoreFailed
                ? "The display settings could not be restored."
                : "The display settings could not be applied.");
        }
        int frameLimit = display.FrameLimit;
        const char* frameLimits[] = {"30 FPS", "60 FPS", "Unlimited"};
        if (DrawDisplayChoice("Frame rate limit", frameLimits[frameLimit], frameLimit, 2))
        {
            preferences.SetFrameLimit(frameLimit);
        }
    }

    // ----- 左の一覧 -----
    void RevealDuringSearch(const char* label)
    {
        if (!s_Filter.IsActive()) return;

        // 検索中の展開で、ふだんの開閉状態を書き換えない。
        ImGui::PushID("Search expansion");
        ImGui::SetNextItemStorageID(ImGui::GetID(label));
        ImGui::PopID();
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    // 分類。中身は呼び出し側が描き、開いていたら最後に TreePop する。
    bool Category(const char* label)
    {
        RevealDuringSearch(label);
        return ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen);
    }

    // keywords は検索だけに使う語。頁の中の項目名でも、その頁を探せるようにする。
    void PageItem(Page page, const char* label, const char* keywords, bool isModified = false)
    {
        if (!s_Filter.PassFilter(label) && !s_Filter.PassFilter(keywords)) return;

        // 未保存の印で ID が変わらないよう、### 以降を ID にする。
        const std::string text = std::string(label) + (isModified ? " *" : "") + "###" + label;
        if (ImGui::Selectable(text.c_str(), s_Page == page))
        {
            s_Page = page;
        }
    }

    // 別の窓を開く項目。この一覧では選択状態を持たない。
    bool LinkItem(const char* label, const char* keywords, const char* tooltip, bool isModified = false)
    {
        if (!s_Filter.PassFilter(label) && !s_Filter.PassFilter(keywords)) return false;

        const std::string text = std::string(label) + (isModified ? " *" : "") + "###" + label;
        const bool isPressed = ImGui::Selectable(text.c_str());
        ImGui::SetItemTooltip("%s", tooltip);
        return isPressed;
    }

    void DrawPageList(SceneEditor& editor)
    {
        s_Filter.Draw("Search", -1.0f);
        ImGui::SetItemTooltip("Filters by name and by the settings each page contains (e.g. shadow, outline, drone).");
        if (Category("Player"))
        {
            PageItem(Page::LucianFootsteps, "Footsteps & foot IK", "lucian foot contact effect landing dash dust ik sole pelvis",
                ImGui_LucianSettings::IsCombatModified());
            PageItem(Page::LucianAppearance, "Appearance", "lucian look face sdf shadow dither fade drone bullet camera outline",
                editor.IsLucianModified() || editor.IsDroneBulletCameraModified());
            PageItem(Page::SwordTrail, "Sword trail", "sword trail refraction distortion brightness", ImGui_LucianSettings::IsSwordTrailModified());
            PageItem(Page::SecondaryMotion, "Secondary motion", "run lean drone hover hang sway ear spring skirt cloth",
                ImGui_LucianSettings::IsSecondaryMotionModified());
            if (LinkItem("Actions & animations -> Action Editor", "action animation transition blend event attack combo camera shot face expression wink",
                "Opens the Action Editor window (actions, animations, blends, camera shots, expressions).",
                editor.GetCharacterSettingsEditor().IsActionSettingsModified || editor.GetCharacterSettingsEditor().IsAnimationDefinitionsModified ||
                editor.IsAnimationModified()))
            {
                ImGui_LucianAnimationEditor::Open();
            }
            ImGui::TreePop();
        }
        if (Category("Enemies"))
        {
            PageItem(Page::EnemyMelee, "Melee robot",
                "enemy robot melee health body walk speed detection range stop distance electric attack discharge charge damage knockback",
                ImGui_CombatSettings::IsEnemyMeleeModified());
            PageItem(Page::EnemyRanged, "Ranged robot",
                "enemy robot ranged health body walk retreat speed detection range shooting attack range cooldown aim muzzle pattern damage",
                ImGui_CombatSettings::IsEnemyRangedModified());
            PageItem(Page::EnemyFlying, "Flying robot",
                "enemy robot flying drone hover height tilt health body shooting attack range retreat cooldown pattern damage",
                ImGui_CombatSettings::IsEnemyFlyingModified());
            PageItem(Page::EnemyBoss, "Boss",
                "enemy robot boss health body model scale size stagger rest electric attack discharge shooting pattern damage",
                ImGui_CombatSettings::IsEnemyBossModified());
            PageItem(Page::EnemyAnimations, "Enemy animations (all robots)",
                "enemy robot animation clip file loop playback speed blend event shoot damage death",
                ImGui_CombatSettings::IsEnemyAnimationsModified());
            PageItem(Page::Bullets, "Bullets (patterns / styles)",
                "bullet pattern style count spread waves aim speed lifetime radius color rim noise highlight blend additive hit effect",
                ImGui_CombatSettings::IsBulletsModified());
            ImGui::TreePop();
        }
        if (Category("Combat feedback"))
        {
            PageItem(Page::HitStop, "Hit stop", "hit stop freeze impact light medium heavy time player enemy kill", s_IsHitStopModified);
            PageItem(Page::HitCameraShake, "Hit camera shake", "camera hit shake amplitude duration cycles medium heavy",
                s_IsGameplayCameraModified);
            PageItem(Page::HitVibration, "Hit vibration", "gamepad controller pad vibration rumble motor hit light medium heavy kill player",
                s_IsHitVibrationModified);
            PageItem(Page::PlayerHit, "Player hit & defeat", "player hit glitch tear color split hud shake invincible death defeated freeze dolly zoom",
                s_IsPlayerHitModified || ImGui_LucianSettings::IsCombatModified());
            PageItem(Page::SwordKill, "Sword kill", "sword kill radial blur swing shake", s_IsSwordKillModified);
            PageItem(Page::JustEvade, "Just evade", "just evade ripple radial blur slow motion time scale detection afterimage clone",
                s_IsJustEvadeModified || ImGui_LucianSettings::IsCombatModified() || ImGui_LucianSettings::IsAfterimageModified());
            ImGui::TreePop();
        }
        if (Category("Camera"))
        {
            PageItem(Page::AreaCameras, "Area cameras (this stage)",
                "camera area profile fov yaw pitch arm length orbit input look ahead spring stage", editor.IsModified());
            PageItem(Page::LockOnCamera, "Lock-on camera", "lock on target framing arm acquire release distance assist look up drone",
                ImGui_LucianSettings::IsCombatModified());
            PageItem(Page::CameraAutoTurn, "Auto turn", "camera auto turn rotate follow behind move direction speed delay yaw",
                s_IsGameplayCameraModified);
            PageItem(Page::CameraOcclusion, "Occlusion fade",
                "camera occlusion fade opacity transparent wall block see through", s_IsGameplayCameraModified);
            ImGui::TreePop();
        }
        if (Category("Visuals"))
        {
            PageItem(Page::Rendering, "Shadows & post-processing",
                "rendering shadow csm bloom tone mapping exposure color grading contrast saturation fxaa anti aliasing",
                editor.IsRenderingModified() || editor.IsOutlineModified());
            PageItem(Page::Outlines, "Object outlines", "outline edge line width color sword drone",
                editor.IsRenderingModified() || editor.IsOutlineModified());
            if (LinkItem("Particle effects -> Particle Effects",
                "particle effect vfx emitter lifetime scale color fade velocity drag texture atlas mesh reload preview play dash shock spark fire smoke electric explosion new rename",
                "Opens the Particle Effects window (create effects, add or remove emitters, tune values).",
                ImGui_ParticleEffects::IsModified()))
            {
                ImGui_ParticleEffects::Open();
            }
            PageItem(Page::Footprints, "Sand footprints", "footprint sand trail track dent depth rim darken", s_IsFootprintsModified);
            PageItem(Page::SceneTransition, "Scene transitions", "scene change fade black transition loading enter leave stage title result", s_IsTransitionModified);
            ImGui::TreePop();
        }
        // ゲームのデータではなく、この PC の設定。
        if (Category("This PC"))
        {
            PageItem(Page::LocalDisplay, "Local display", "window mode borderless resolution frame rate fps limit display");
            PageItem(Page::EditorCamera, "Editor camera (F1)", "free camera f1 move speed mouse sensitivity pitch invert position yaw");
            ImGui::TreePop();
        }
    }

    // ----- 全部保存 -----
    template <typename Save>
    ImGui_GameSettings::UnsavedItem FlagItem(const char* label, bool& flag, Save save)
    {
        return {label, [&flag, save](std::string& message)
        {
            if (!save(message)) return false;
            flag = false;
            return true;
        }};
    }

    std::vector<ImGui_GameSettings::UnsavedItem> CollectUnsaved(SceneEditor& editor, Game& game)
    {
        std::vector<ImGui_GameSettings::UnsavedItem> items;
        if (ImGui_LucianSettings::IsCombatModified())
        {
            items.push_back({"Footsteps, lock-on camera, hit invincibility & just evade (lucian.json)", ImGui_LucianSettings::SaveCombat});
        }
        if (editor.IsLucianModified() && editor.IsLucianLoaded())
        {
            items.push_back({"Appearance", [&editor](std::string& m) { return editor.SaveLucianSettings(m); }});
        }
        if (editor.IsDroneBulletCameraModified())
        {
            items.push_back({"Drone bullet distance fade", [&editor](std::string& m) { return editor.SaveDroneBulletCameraSettings(m); }});
        }
        // 主役から直接読む頁。主役がいないと編集もできないので、いないときは載せない。
        if (LucianCharacter* player = FindPlayer(game))
        {
            if (ImGui_LucianSettings::IsAfterimageModified())
            {
                items.push_back({"Afterimage", [player](std::string& m) { return ImGui_LucianSettings::SaveAfterimage(*player, m); }});
            }
            if (ImGui_LucianSettings::IsSwordTrailModified())
            {
                items.push_back({"Sword trail", [player](std::string& m) { return ImGui_LucianSettings::SaveSwordTrail(*player, m); }});
            }
            if (ImGui_LucianSettings::IsSecondaryMotionModified())
            {
                items.push_back({"Secondary motion", [player](std::string& m) { return ImGui_LucianSettings::SaveSecondaryMotion(*player, m); }});
            }
        }
        ImGui_CombatSettings::AddUnsaved(items);
        if (s_IsTransitionModified) items.push_back(FlagItem("Scene transitions", s_IsTransitionModified, [](std::string& m)
            {
                const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
                return scenes && SceneFlowLoader::SaveTransition(scenes->GetTransitionSettings(), m);
            }));
        if (s_IsHitStopModified) items.push_back(FlagItem("Hit stop", s_IsHitStopModified,
            [](std::string& m) { return HitStopSettingsLoader::Save(HitStop::Settings, m); }));
        if (s_IsHitVibrationModified) items.push_back(FlagItem("Hit vibration", s_IsHitVibrationModified,
            [](std::string& m) { return HitVibrationSettingsLoader::Save(HitVibration::Settings, m); }));
        if (s_IsPlayerHitModified) items.push_back(FlagItem("Player hit & defeat", s_IsPlayerHitModified,
            [](std::string& m) { return PlayerHitFeedbackSettingsLoader::Save(PlayerHitFeedback::Settings, m); }));
        if (s_IsSwordKillModified) items.push_back(FlagItem("Sword kill", s_IsSwordKillModified,
            [](std::string& m) { return SwordKillFeedbackSettingsLoader::Save(SwordKillFeedback::Settings, m); }));
        if (s_IsJustEvadeModified) items.push_back(FlagItem("Just evade", s_IsJustEvadeModified,
            [](std::string& m) { return JustEvadeFeedbackSettingsLoader::Save(JustEvadeFeedback::Settings, m); }));
        if (s_IsGameplayCameraModified) items.push_back(FlagItem("Hit camera shake, occlusion fade & auto turn", s_IsGameplayCameraModified,
            [](std::string& m)
            {
                const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
                return cameras && GameplayCameraSettingsLoader::Save(cameras->GetGameplayCameraSettings(), m);
            }));
        if (editor.IsRenderingModified() || editor.IsOutlineModified())
        {
            items.push_back({"Shadows, post-processing & outlines", [&editor, &game](std::string& m)
            {
                return editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), m);
            }});
        }
        if (s_IsFootprintsModified) items.push_back(FlagItem("Sand footprints", s_IsFootprintsModified,
            [&game](std::string& m) { return FootprintSettingsLoader::SaveLook(game.GetFootprintSettings(), m); }));
        if (ImGui_ParticleEffects::IsModified())
        {
            items.push_back({"Particle effects", [](std::string& m) { return ImGui_ParticleEffects::Save(m); }});
        }
        ImGui_StageMechanisms::AddUnsaved(items);
        // 区域の鏡頭は関卡ファイルに入る。新しい関卡は名前を決める必要があるので、ここでは保存しない。
        if (editor.HasDefinition() && editor.IsModified() && !editor.GetSourcePath().empty())
        {
            items.push_back({"This stage (areas, cameras, objects)", [&editor](std::string&)
            {
                editor.RequestSave(editor.GetSourcePath());
                return true;
            }});
        }
        return items;
    }

    void DrawUnsavedBar(SceneEditor& editor, Game& game)
    {
        std::vector<ImGui_GameSettings::UnsavedItem> items = CollectUnsaved(editor, game);
        if (items.empty())
        {
            ImGui::TextDisabled("All settings saved.");
            return;
        }
        std::string names;
        for (const ImGui_GameSettings::UnsavedItem& item : items)
        {
            names += (names.empty() ? "" : ", ") + item.Label;
        }
        if (ImGui::Button("Save all"))
        {
            std::string failures;
            for (ImGui_GameSettings::UnsavedItem& item : items)
            {
                std::string message;
                if (!item.Save(message))
                {
                    failures += (failures.empty() ? "" : "\n") + item.Label + ": " + message;
                }
            }
            editor.SetMessage(failures.empty()
                ? "Saved all settings. Running enemies use the new values after the stage restarts."
                : "Some settings were not saved:\n" + failures);
        }
        ImGui::SetItemTooltip("Saves every page listed here. The Action Editor saves on its own.");
        ImGui::SameLine();
        ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "Unsaved (%d):", static_cast<int>(items.size()));
        ImGui::SameLine();
        ImGui::TextWrapped("%s", names.c_str());
    }

    void DrawPage(SceneEditor& editor, Game& game)
    {
        switch (s_Page)
        {
        case Page::None: ImGui::TextDisabled("Choose a page on the left."); break;
        case Page::LucianFootsteps: ImGui_LucianSettings::DrawCombat(editor, FindPlayer(game), ImGui_LucianSettings::CombatPage::Footsteps); break;
        case Page::LucianAppearance: ImGui_LucianSettings::DrawAppearance(editor); break;
        case Page::SwordTrail: WithPlayer(game, [](LucianCharacter& player) { ImGui_LucianSettings::DrawSwordTrail(player); }); break;
        case Page::SecondaryMotion: WithPlayer(game, [](LucianCharacter& player) { ImGui_LucianSettings::DrawSecondaryMotion(player); }); break;
        case Page::EnemyMelee: ImGui_CombatSettings::DrawEnemyMelee(editor); break;
        case Page::EnemyRanged: ImGui_CombatSettings::DrawEnemyRanged(editor); break;
        case Page::EnemyFlying: ImGui_CombatSettings::DrawEnemyFlying(editor); break;
        case Page::EnemyBoss: ImGui_CombatSettings::DrawEnemyBoss(editor); break;
        case Page::EnemyAnimations: ImGui_CombatSettings::DrawEnemyAnimations(editor); break;
        case Page::Bullets: ImGui_CombatSettings::DrawBullets(editor); break;
        case Page::HitStop: DrawHitStop(editor); break;
        case Page::HitCameraShake: DrawGameplayCamera(editor, game, Page::HitCameraShake); break;
        case Page::HitVibration: DrawHitVibration(editor); break;
        case Page::PlayerHit: DrawPlayerHitFeedback(editor, game); break;
        case Page::SwordKill: DrawSwordKillFeedback(editor); break;
        case Page::JustEvade: DrawJustEvadeFeedback(editor, game); break;
        case Page::AreaCameras: DrawAreaCameras(editor); break;
        case Page::LockOnCamera: ImGui_LucianSettings::DrawCombat(editor, FindPlayer(game), ImGui_LucianSettings::CombatPage::LockOn); break;
        case Page::CameraAutoTurn: DrawGameplayCamera(editor, game, Page::CameraAutoTurn); break;
        case Page::CameraOcclusion: DrawGameplayCamera(editor, game, Page::CameraOcclusion); break;
        case Page::Rendering: DrawRendering(editor, game, false); break;
        case Page::Outlines: DrawRendering(editor, game, true); break;
        case Page::Footprints: DrawFootprints(editor, game); break;
        case Page::SceneTransition: DrawSceneTransition(editor); break;
        case Page::LocalDisplay: DrawLocalDisplay(game); break;
        case Page::EditorCamera: ImGui_CameraDebug::DrawEditorCamera(); break;
        }
    }
}

// ===== 外部からの要求 =====

void ImGui_GameSettings::Open(Page page)
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::GameSettings) = true;
    s_IsFocusRequested = true;
    if (page != Page::None)
    {
        s_Page = page;
    }
}

void ImGui_GameSettings::FocusOutline(SceneObjectType type)
{
    s_OutlineFocus = static_cast<int>(type);
    Open(Page::Outlines);
}

void ImGui_GameSettings::FocusAreaCamera(const std::string& profileId)
{
    s_AreaCamera = profileId;
    Open(Page::AreaCameras);
}

// ===== 毎フレーム =====

void ImGui_GameSettings::Draw(SceneEditor& editor, Game& game)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::GameSettings);
    if (!isOpen) return;

    if (std::exchange(s_IsFocusRequested, false))
    {
        ImGui::SetNextWindowFocus();
    }
    // 保存済みの配置にこの窓がまだないときは、Inspector と同じ場所の分頁にする。
    if (const ImGuiWindow* inspector = ImGui::FindWindowByName(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector));
        inspector && inspector->DockId != 0)
    {
        ImGui::SetNextWindowDockID(inspector->DockId, ImGuiCond_FirstUseEver);
    }
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::GameSettings), &isOpen))
    {
        DrawUnsavedBar(editor, game);
        ImGui::Separator();
        if (ImGui::BeginChild("Pages", ImVec2(230.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_ResizeX))
        {
            DrawPageList(editor);
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (ImGui::BeginChild("Page"))
        {
            ImGui::PushItemWidth(-150.0f);
            DrawPage(editor, game);
            if (!editor.GetMessage().empty())
            {
                ImGui::Separator();
                ImGui::TextWrapped("%s", editor.GetMessage().c_str());
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
    }
    ImGui::End();
}
