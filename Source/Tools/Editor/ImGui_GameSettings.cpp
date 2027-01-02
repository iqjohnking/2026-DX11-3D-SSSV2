#include "Tools/Editor/ImGui_GameSettings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Camera/CameraManager.h"
#include "Camera/CameraShotSettingsLoader.h"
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
#include "Object/Character/CharacterEvent.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Tools/Editor/Character/ImGui_CombatSettings.h"
#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/ImGui_CombatHUD.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Debug/ImGui_CameraDebug.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"
#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"
#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/Editor/SettingNameReferences.h"
#include "Tools/ImGui_ConfirmDialog.h"
#include "Tools/ImGui_NamedList.h"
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
    bool s_HasMatch = true;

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

    void DrawJustEvadeFeedback()
    {
        JustEvadeFeedbackSettings& settings = JustEvadeFeedback::Settings;
        bool isChanged = false;
        isChanged |= ImGui::DragFloat("Slow motion radial blur", &settings.BlurStrength, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Blur in (sec)", &settings.BlurFadeSeconds, 0.005f, 0.0f, 3.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Blur out (sec)", &settings.CounterBlurOutSeconds, 0.005f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple width", &settings.RippleWidth, 0.005f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple strength", &settings.RippleStrength, 0.001f, 0.0f, 0.2f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple radius", &settings.RippleRadius, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Final radius as a ratio of the screen height.");
        isChanged |= ImGui::DragFloat("Ripple time (sec)", &settings.RippleSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SeparatorText("Just evade counters (light / ground heavy / air heavy)");
        isChanged |= ImGui::DragFloat("Light hit stop (sec, 0 = default)", &settings.WarpHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (isChanged)
        {
            s_IsJustEvadeModified = true;
        }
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

    // 再生中の運鏡には触れず、保存または再読込した設定を次の開始時から使う。
    CameraShotPresets s_ShotDraft;
    bool s_IsShotModified = false;
    std::string s_ModifiedEvadeShot;
    bool s_IsEvadePlayerModified = false;
    LucianJustEvadeSettings s_Evade;
    LucianAfterimageSettings s_Afterimage;

    bool IsEvadeModified()
    {
        return s_IsEvadePlayerModified || s_IsJustEvadeModified || !s_ModifiedEvadeShot.empty();
    }

    bool AreShotsModified()
    {
        return s_IsShotModified || !s_ModifiedEvadeShot.empty();
    }
    std::string s_ShotToEdit;
    std::string s_SelectedShot;
    ImGui_NamedList::State s_ShotList;
    // イベントの参照は保存時にまとめて書き換える。
    NamedList::PendingRenames s_ShotRenames;
    // 運鏡は動作イベントだけが "Camera:<名前>" と書いて参照する。
    constexpr SettingNameReferences::Format kShotReferences = {.EventPrefix = CharacterEvent::kShot, .DefinitionFile = "camera_shots.json"};

    template <typename Visit>
    void VisitLucianEventNames(LucianActionSettingsSet& settings, Visit visit)
    {
        for (const LucianActionTable::ActionSettingsEntry& row : LucianActionTable::kActionSettings)
        {
            for (LucianActionEventDefinition& event : (settings.*row.Settings).Events) visit(event.Name);
        }
    }

    // 読み込み済みの値も新しい名前へ移し、後の保存で旧名へ戻らないようにする。
    void RenameLoadedShotEvents(SceneEditor& editor, Game& game)
    {
        const auto rename = [](std::string& eventName)
        {
            if (CharacterEvent::GetKind(eventName) != CharacterEvent::Kind::Shot) return;
            eventName = std::string(CharacterEvent::kShot) + s_ShotRenames.GetCurrentName(std::string(CharacterEvent::Resource(eventName)));
        };
        VisitLucianEventNames(editor.GetCharacterSettingsEditor().ActionSettings, rename);
        ImGui_CombatSettings::VisitAnimationEventNames(rename);
        if (LucianCharacter* player = FindPlayer(game))
        {
            LucianActionSettingsSet settings = player->GetActionSettings();
            VisitLucianEventNames(settings, rename);
            player->SetActionSettings(settings);
        }
    }

    // 保存済みのイベントと、未保存の編集稿のイベントの両方から使用箇所を探す。
    std::vector<std::string> FindShotUsers(SceneEditor& editor, const std::string& name)
    {
        const std::string savedName = s_ShotRenames.GetSavedName(name);
        std::vector<std::string> users = SettingNameReferences::FindFileReferences(kShotReferences, savedName);
        if (!users.empty()) return users;

        const std::string eventName = std::string(CharacterEvent::kShot) + savedName;
        VisitLucianEventNames(editor.GetCharacterSettingsEditor().ActionSettings, [&](const std::string& event)
        {
            if (event == eventName) users.push_back("unsaved Lucian actions");
        });
        ImGui_CombatSettings::VisitAnimationEventNames([&](const std::string& event)
        {
            if (event == eventName) users.push_back("unsaved enemy animations");
        });
        return users;
    }

    bool SaveCameraShots(SceneEditor& editor, Game& game, std::string& message)
    {
        CameraShotPresets saved;
        if (!CameraShotSettingsLoader::Load(saved, message)) return false;
        // 参照を書き換え終えるまで旧名も残し、途中で失敗しても参照先がなくならないようにする。
        CameraShotPresets transitional = s_ShotDraft;
        for (const auto& [name, shot] : saved)
        {
            if (s_ShotDraft.contains(s_ShotRenames.GetCurrentName(name)))
            {
                transitional.emplace(name, shot);
                continue;
            }
            // 消したあとに、動作のイベントで選ばれていないか確認する。
            const std::vector<std::string> users = FindShotUsers(editor, name);
            if (users.empty()) continue;

            message = "Not saved. Deleted camera shot \"" + name + "\" is still used by " + users.front() + ".";
            return false;
        }
        std::vector<std::string> changedFiles;
        if (!s_ShotRenames.IsEmpty() &&
            (!CameraShotSettingsLoader::Save(transitional, message) ||
            !SettingNameReferences::RenameInFiles(kShotReferences, s_ShotRenames.GetNames(), changedFiles, message)))
        {
            return false;
        }
        if (!CameraShotSettingsLoader::Save(s_ShotDraft, message)) return false;

        CameraManager::GetInstance()->SetShotPresets(s_ShotDraft);
        if (!s_ShotRenames.IsEmpty())
        {
            RenameLoadedShotEvents(editor, game);
        }
        s_ShotRenames.Reset(s_ShotDraft);
        s_IsShotModified = false;
        s_ModifiedEvadeShot.clear();
        message = "Saved camera shots.";
        return true;
    }

    void PrepareShotDraft()
    {
        if (AreShotsModified() || (!ImGui::IsWindowAppearing() && !s_ShotDraft.empty())) return;
        s_ShotDraft = CameraManager::GetInstance()->GetShotPresets();
        s_ShotRenames.Reset(s_ShotDraft);
    }

    std::string JustEvadeShotName(const LucianActionSettingsSet& actions)
    {
        for (const LucianActionEventDefinition& event : actions.JustEvade.Events)
        {
            if (event.TimeBasis == LucianEventTime::ClipRatio || event.Time != 0.0f) continue;
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Camera)
            {
                return std::string(GetLucianActionEventResourceName(event.Name));
            }
        }
        return {};
    }

    void ApplyEvadeShot(const std::string& name, const CameraShotSettings& shot)
    {
        // 他の運鏡の下書きは反映しない。改名の保存まではイベントが旧名を使う。
        const auto cameras = CameraManager::GetInstance();
        CameraShotPresets presets = cameras->GetShotPresets();
        presets.insert_or_assign(name, shot);
        cameras->SetShotPresets(presets);
        if (!s_ModifiedEvadeShot.empty() && s_ModifiedEvadeShot != name)
        {
            s_IsShotModified = true;
        }
        s_ModifiedEvadeShot = name;
    }

    bool DrawShotFields(CameraShotSettings& shot, const LucianCharacter* player, bool isEvadePage)
    {
        const auto Number = [](const char* label, float& value)
        {
            return ImGui::InputFloat(label, &value, 0.01f, 0.1f, "%.4f");
        };
        bool isChanged = false;
        ImGui::SeparatorText("Timing");
        isChanged |= ImGui::Checkbox("Use real seconds", &shot.IsRealTime);
        ImGui::SetItemTooltip("Ignores slow motion. Hit stop still pauses the shot.");
        isChanged |= ImGui::Checkbox("Blend from zero", &shot.IsBlendedFromZero);
        ImGui::SetItemTooltip("Start at zero weight even when replacing another shot.");
        isChanged |= Number("Blend in seconds", shot.BlendInSeconds);
        if (ImGui::Checkbox("Hold through run", &shot.IsHeldThroughRun))
        {
            if (shot.IsHeldThroughRun) shot.IsHeldUntilActionEnd = false;
            isChanged = true;
        }
        ImGui::SetItemTooltip("Extends Lucian's forward dash shot through the following run.");
        if (!shot.IsHeldThroughRun)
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
        int mode = shot.CharacterRelative.has_value() ? 1 : 0;
        if (ImGui::Combo("Mode", &mode, "Offset\0Character Relative\0"))
        {
            if (mode == 1)
            {
                const Camera& camera = CameraManager::GetInstance()->GetCamera();
                Vector3 direction = camera.GetTarget() - camera.GetPosition();
                direction.y = 0.0f;
                const float originY = player ? player->GetWorldPosition().y : 0.0f;
                auto& view = shot.CharacterRelative.emplace();
                view.Distance = std::max(direction.Length(), 0.01f);
                view.Height = camera.GetPosition().y - originY;
                view.LookAtHeight = camera.GetTarget().y - originY;
                view.FieldOfViewDegrees = std::clamp(DirectX::XMConvertToDegrees(camera.GetFieldOfView()), 1.0f, 169.0f);
            }
            else
            {
                shot.CharacterRelative.reset();
            }
            isChanged = true;
        }
        isChanged |= ImGui::DragFloat("Roll (deg)", &shot.Offset.RollDegrees, 0.25f, -180.0f, 180.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Positive rotates the picture clockwise. Negative rotates it counterclockwise.");
        if (shot.CharacterRelative.has_value())
        {
            auto& view = *shot.CharacterRelative;
            int direction = view.IsTargetAxisEnabled ? 1 : 0;
            if (ImGui::Combo("Direction", &direction, "Current Camera\0Target Axis\0"))
            {
                view.IsTargetAxisEnabled = direction == 1;
                isChanged = true;
            }
            if (view.IsTargetAxisEnabled)
            {
                isChanged |= ImGui::SliderFloat("Axis angle (deg)", &view.AxisAngleDegrees, 0.0f, 90.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Uses the side closest to the starting camera. Zero is directly behind the player.");
                isChanged |= ImGui::SliderFloat("Target ratio", &view.TargetRatio, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Horizontal focus: 0 = player, 0.5 = midpoint, 1 = target.");
                ImGui::TextWrapped("Preview uses the locked enemy. Without a target the starting camera yaw is kept.");
            }
            ImGui::TextWrapped("Heights are relative to the player's feet.");
            isChanged |= Number("Horizontal distance (m)", view.Distance);
            isChanged |= Number("Camera height (m)", view.Height);
            isChanged |= Number("Look-at height (m)", view.LookAtHeight);
            isChanged |= ImGui::DragFloat("FOV (deg)", &view.FieldOfViewDegrees, 0.25f, 1.0f, 169.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            view.Distance = std::max(view.Distance, 0.01f);
        }
        else
        {
            isChanged |= Number("Arm length offset", shot.Offset.ArmLength);
            ImGui::SetItemTooltip("Negative moves the camera closer.");
            isChanged |= Number("FOV offset (deg)", shot.Offset.FieldOfViewDegrees);
            isChanged |= Number("Yaw offset (deg)", shot.Offset.YawDegrees);
            isChanged |= Number("Pitch offset (deg)", shot.Offset.PitchDegrees);
            ImGui::SetItemTooltip("Positive raises the camera to look down.");
            isChanged |= ImGui::SliderFloat("FOV reduction", &shot.Offset.FieldOfViewReduction, 0.0f, 0.9f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::SliderFloat("Target focus", &shot.Offset.TargetFocus, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Frame the midpoint between the player and the attack target or locked enemy.");
            ImGui::SeparatorText("Offsets (x: camera right, y: world up, z: horizontal forward)");
            isChanged |= ImGui::InputFloat3("Position offset", &shot.Offset.Position.x, "%.3f");
            ImGui::SetItemTooltip("Moves the camera; it keeps looking at the same point. Not pushed out of walls.");
            isChanged |= ImGui::InputFloat3("Look-at offset", &shot.Offset.LookAt.x, "%.3f");
        }
        ImGui::SeparatorText("Shake on start");
        isChanged |= ImGui::DragFloat("Amplitude (deg)", &shot.Shake.AmplitudeDegrees, 0.01f, 0.0f, 89.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= Number("Duration (real sec)", shot.Shake.DurationSeconds);
        isChanged |= Number("Cycles", shot.Shake.Cycles);
        ImGui::TextDisabled("Set amplitude to zero to disable shake.");
        shot.Shake.DurationSeconds = std::max(shot.Shake.DurationSeconds, 0.0f);
        shot.Shake.Cycles = std::max(shot.Shake.Cycles, 0.0f);
        // 読み込み時の範囲に収め、下書きが保存できない値にならないようにする。
        shot.BlendInSeconds = std::max(shot.BlendInSeconds, 0.0f);
        shot.HoldSeconds = std::max(shot.HoldSeconds, 0.0f);
        shot.BlendOutSeconds = std::max(shot.BlendOutSeconds, 0.0f);
        shot.Offset.FieldOfViewDegrees = std::clamp(shot.Offset.FieldOfViewDegrees, -169.0f, 169.0f);
        shot.Offset.PitchDegrees = std::clamp(shot.Offset.PitchDegrees, -88.0f, 88.0f);
        if (ImGui::Button("Preview"))
        {
            CameraShotSettings preview = shot;
            if (preview.IsHeldUntilActionEnd && isEvadePage)
            {
                preview.IsHeldUntilActionEnd = false;
                preview.HoldSeconds = std::max(0.0f, s_Evade.SlowSeconds - preview.BlendInSeconds);
            }
            CameraManager::GetInstance()->StartShot(preview);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Plays this draft now (3D free camera only). Ending the current action ends it early.");
        return isChanged;
    }

    bool SaveJustEvade(std::string& message)
    {
        if (!s_ModifiedEvadeShot.empty())
        {
            CameraShotPresets saved;
            if (!CameraShotSettingsLoader::Load(saved, message)) return false;
            const auto draft = s_ShotDraft.find(s_ShotRenames.GetCurrentName(s_ModifiedEvadeShot));
            const auto target = saved.find(s_ModifiedEvadeShot);
            if (draft == s_ShotDraft.end() || target == saved.end())
            {
                message = "Missing camera shot: " + s_ModifiedEvadeShot;
                return false;
            }
            target->second = draft->second;
            if (!CameraShotSettingsLoader::Save(saved, message)) return false;
            s_ModifiedEvadeShot.clear();
        }
        if (s_IsEvadePlayerModified && !LucianDataLoader::SaveJustEvadeSettings(s_Evade, s_Afterimage, message)) return false;
        s_IsEvadePlayerModified = false;
        if (s_IsJustEvadeModified && !JustEvadeFeedbackSettingsLoader::Save(JustEvadeFeedback::Settings, message)) return false;
        s_IsJustEvadeModified = false;
        message = "Saved Just Evade.";
        return true;
    }

    bool ReloadJustEvade(const std::string& name, std::string& message)
    {
        // 全部読めてから反映し、他の頁の未保存の値は残す。
        LucianCharacterData data;
        JustEvadeFeedbackSettings feedback;
        CameraShotPresets shots;
        if (!LucianDataLoader::LoadCharacter(data, message) ||
            !JustEvadeFeedbackSettingsLoader::Load(feedback, message) ||
            !CameraShotSettingsLoader::Load(shots, message)) return false;

        if (!name.empty())
        {
            const auto saved = shots.find(name);
            const auto draft = s_ShotDraft.find(s_ShotRenames.GetCurrentName(name));
            if (saved == shots.end() || draft == s_ShotDraft.end())
            {
                message = "Missing camera shot: " + name;
                return false;
            }
            draft->second = saved->second;
            ApplyEvadeShot(name, saved->second);
            s_ModifiedEvadeShot.clear();
        }
        s_Evade = data.JustEvade;
        s_Afterimage = data.Afterimage;
        JustEvadeFeedback::Settings = feedback;
        s_IsEvadePlayerModified = false;
        s_IsJustEvadeModified = false;
        message = "Reloaded Just Evade.";
        return true;
    }

    void DrawJustEvade(SceneEditor& editor, Game& game)
    {
        static bool s_IsLoaded = false;
        static std::string s_SavedShotName;
        std::string message;
        if (!s_IsLoaded)
        {
            LucianCharacterData data;
            if (!LucianDataLoader::LoadCharacter(data, message))
            {
                ImGui::TextWrapped("%s", message.c_str());
                return;
            }
            s_Evade = data.JustEvade;
            s_Afterimage = data.Afterimage;
            s_SavedShotName = JustEvadeShotName(data.ActionSettings);
            s_IsLoaded = true;
        }
        PrepareShotDraft();
        LucianCharacter* player = FindPlayer(game);
        const std::string name = player ? JustEvadeShotName(player->GetActionSettings()) : s_SavedShotName;
        const BarAction action = ImGui_SettingsBar::Draw("JustEvade", "Just Evade",
            "lucian.json / camera_shots.json / just_evade_feedback.json", ImGui_SettingsBar::kLive, IsEvadeModified());
        if (action == BarAction::Save) SaveJustEvade(message);
        if (action == BarAction::Reload) ReloadJustEvade(name, message);
        if (!message.empty()) editor.SetMessage(message);
        ImGui::TextDisabled("Changes apply to the next Just Evade. No stage restart needed.");

        ImGui::SeparatorText("Detection");
        bool isChanged = ImGui::DragFloat("Detection radius scale", &s_Evade.RadiusScale, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::Checkbox("Ignore evaded attack", &s_Evade.IsEvadedAttackIgnored);
        isChanged |= ImGui::DragFloat("Post invincibility (sec)", &s_Evade.PostInvincibilitySeconds, 0.01f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Message duration (sec)", &s_Evade.MessageSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SeparatorText("Slow Motion");
        isChanged |= ImGui::DragFloat("Slow time scale", &s_Evade.SlowTimeScale, 0.01f, 0.01f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Slow duration (sec)", &s_Evade.SlowSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::CollapsingHeader("Camera Shot", ImGuiTreeNodeFlags_DefaultOpen))
        {
            const auto shot = s_ShotDraft.find(s_ShotRenames.GetCurrentName(name));
            if (shot != s_ShotDraft.end())
            {
                ImGui::Text("Shared preset: %s", shot->first.c_str());
                if (DrawShotFields(shot->second, player, true))
                {
                    ApplyEvadeShot(name, shot->second);
                }
            }
            else
            {
                ImGui::TextDisabled("No camera shot found at the start of JustEvade.");
            }
        }
        if (ImGui::CollapsingHeader("Post Effect & Counter Attack", ImGuiTreeNodeFlags_DefaultOpen))
        {
            DrawJustEvadeFeedback();
        }
        if (ImGui::CollapsingHeader("Afterimage"))
        {
            isChanged |= ImGui_LucianSettings::DrawAfterimage(s_Afterimage);
        }
        s_IsEvadePlayerModified |= isChanged;
        if (player)
        {
            player->SetJustEvadeSettings(s_Evade);
            if (LucianAfterimages* afterimages = player->GetAfterimages())
            {
                afterimages->SetPlaybackSettings(s_Afterimage);
            }
        }
    }

    void DrawCameraShots(SceneEditor& editor, Game& game)
    {
        const auto cameras = CameraManager::GetInstance();
        PrepareShotDraft();
        const BarAction action = ImGui_SettingsBar::Draw("CameraShots", "All characters", CameraShotSettingsLoader::kPath,
            "Just Evade updates live. Save or reload other shots to apply.", AreShotsModified());
        std::string message;
        if (action == BarAction::Save) SaveCameraShots(editor, game, message);
        if (action == BarAction::Reload && CameraShotSettingsLoader::Load(s_ShotDraft, message))
        {
            cameras->SetShotPresets(s_ShotDraft);
            s_ShotRenames.Reset(s_ShotDraft);
            s_IsShotModified = false;
            s_ModifiedEvadeShot.clear();
            message = "Reloaded camera shots.";
        }
        if (!message.empty()) editor.SetMessage(message);
        if (!s_ShotToEdit.empty())
        {
            // 改名を保存するまで、イベントは旧名のまま開いてくる。
            s_SelectedShot = s_ShotRenames.GetCurrentName(std::exchange(s_ShotToEdit, {}));
            s_ShotList.IsScrollRequested = true;
            ImGui::SetScrollY(0.0f);
        }
        const ImGui_NamedList::Rules rules{
            .NewName = "NewShot",
            .FindUsers = [&editor](const std::string& name) { return FindShotUsers(editor, name); },
            .Renames = &s_ShotRenames,
        };
        const NamedList::Change change = ImGui_NamedList::DrawButtons(s_ShotList, rules, s_ShotDraft, s_SelectedShot);
        s_IsShotModified |= NamedList::ApplyChange(change, s_ShotDraft,
            CameraShotSettings{{}, 0.15f, 0.5f, false, 0.3f}, s_SelectedShot, &s_ShotRenames);
        ImGui::TextWrapped("Saving a rename also updates the events that use it. Restart the stage to update running enemies.");
        CameraShotSettings* selected = ImGui_NamedList::DrawList(s_ShotList, rules, s_ShotDraft, s_SelectedShot);
        if (!selected) return;

        const LucianCharacter* player = FindPlayer(game);
        if (!DrawShotFields(*selected, player, false)) return;
        const std::string name = s_ShotRenames.GetSavedName(s_SelectedShot);
        if (player && name == JustEvadeShotName(player->GetActionSettings()))
        {
            ApplyEvadeShot(name, *selected);
        }
        else
        {
            s_IsShotModified = true;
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
            ImGui::SetItemTooltip("ダッシュやノックバックで残る溝の半径。");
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

    // ESC と同じ表示名と選択肢を使う。
    std::string PreferenceText(const UiTextData& texts, UiTextId id)
    {
        const std::wstring& text = texts.GetText(id);
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (size <= 1) return {};
        std::string result(size, ' ');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, result.data(), size, nullptr, nullptr);
        result.pop_back();
        return result;
    }

    bool DrawBindings(ControlBindingsData& controls, std::string& message)
    {
        bool isChanged = false;
        static int s_Device = 0;
        ImGui::TextUnformatted("Input device");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::Combo("##Device", &s_Device, "Keyboard\0Mouse\0Gamepad\0");
        const BindingDevice device = static_cast<BindingDevice>(s_Device);
        ImGui::TextWrapped("Choosing an assigned button swaps the two bindings.");
        for (const auto& info : ControlBindings::GetActions())
        {
            if (info.IsUnimplemented || !ControlBindings::IsEditable(info.Action, device)) continue;
            ImGui::PushID(info.Key);
            ImGui::Text("%s%s", info.Key, device == BindingDevice::Gamepad && info.IsGamepadCombo ? " (combo)" : "");
            const auto value = controls.Get(info.Action, device);
            const char* name = ControlBindings::FindName(device, value);
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::BeginCombo("##Binding", name ? name : "Unassigned"))
            {
                for (const auto& input : ControlBindings::GetInputs(device))
                {
                    if (ControlBindings::IsReserved(controls, info.Action, device, input.Value)) continue;
                    if (ImGui::Selectable(input.Name, value == input.Value))
                    {
                        RebindableAction swapped = info.Action;
                        const auto result = ControlBindings::Assign(controls, info.Action, device, input.Value, swapped);
                        if (result == ControlBindings::AssignResult::Reserved)
                        {
                            message = "This combination is reserved.";
                        }
                        else if (result != ControlBindings::AssignResult::Unchanged)
                        {
                            isChanged = true;
                            message.clear();
                            if (result == ControlBindings::AssignResult::Swapped)
                            {
                                message = std::string("Swapped with ") + ControlBindings::GetAction(swapped).Key;
                            }
                        }
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::SmallButton("Reset action..."))
            {
                ImGui::OpenPopup("Reset action?");
            }
            if (ImGui_ConfirmDialog::Begin("Reset action?"))
            {
                ImGui::TextUnformatted("Restore this action's default keys on all devices?");
                if (ImGui_ConfirmDialog::DrawButtons("Reset") == ImGui_ConfirmDialog::Result::Confirmed)
                {
                    message.clear();
                    for (int column = 0; column < static_cast<int>(BindingDevice::Count); ++column)
                    {
                        const BindingDevice target = static_cast<BindingDevice>(column);
                        if (!ControlBindings::IsEditable(info.Action, target)) continue;
                        const std::uint32_t original = info.Defaults[column];
                        RebindableAction swapped = info.Action;
                        if (original == 0)
                        {
                            controls.Set(info.Action, target, 0);
                        }
                        else if (ControlBindings::Assign(controls, info.Action, target, original, swapped) == ControlBindings::AssignResult::Reserved)
                        {
                            message = "A reserved combination prevented a full reset.";
                        }
                    }
                    isChanged = true;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        return isChanged;
    }

    void DrawPreferences(Game& game, PreferencePage page)
    {
        PlayerPreferencesController& preferences = game.GetPreferences();
        const UiTextData& texts = game.GetUiTexts();
        const PlayerPreferencesData& current = preferences.GetCurrent();
        PlayerPreferencesData next = current;
        static std::string s_Message;
        static PreferencePage s_LastPage = page;
        if (s_LastPage != page)
        {
            s_Message.clear();
            s_LastPage = page;
        }
        ImGui::TextWrapped("This PC only. Changes apply and save automatically to %s.", PlayerPreferences::kPath);
        if (preferences.HasPendingDisplaySettings()) return;
        if (preferences.HasUnsavedChanges() && ImGui::Button("Retry saving preferences"))
        {
            preferences.SaveIfDirty();
        }
        const auto displayMessage = preferences.GetDisplaySettingsMessage();
        if (page == PreferencePage::Display && displayMessage)
        {
            ImGui::TextWrapped("%s", PreferenceText(texts, *displayMessage).c_str());
        }
        if (!s_Message.empty())
        {
            ImGui::TextWrapped("%s", s_Message.c_str());
        }
        bool isChanged = false;
        const PlayerPreferencesData defaults;
        if (ImGui::Button("Reset this page..."))
        {
            ImGui::OpenPopup("Reset this page?");
        }
        if (ImGui_ConfirmDialog::Begin("Reset this page?"))
        {
            ImGui::TextUnformatted("Restore every setting on this page to its default?");
            if (ImGui_ConfirmDialog::DrawButtons("Reset") == ImGui_ConfirmDialog::Result::Confirmed)
            {
                s_Message.clear();
                if (page == PreferencePage::Controls)
                {
                    next.Controls = defaults.Controls;
                }
                for (const PreferenceBinding& binding : PlayerPreferences::GetBindings())
                {
                    if (binding.Page != page) continue;
                    PlayerPreferences::SetValue(next, binding, PlayerPreferences::GetValue(defaults, binding));
                }
                isChanged = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (page == PreferencePage::Controls)
        {
            isChanged |= DrawBindings(next.Controls, s_Message);
        }
        for (const PreferenceOption& option : preferences.GetOptions())
        {
            if (!option.Binding || option.Binding->Page != page) continue;
            const PreferenceBinding& binding = *option.Binding;
            ImGui::PushID(binding.Key);
            ImGui::TextWrapped("%s", PreferenceText(texts, binding.LabelId).c_str());
            if (binding.Toggle)
            {
                bool& enabled = next.*binding.Toggle;
                isChanged |= ImGui::Checkbox(enabled ? "On###Value" : "Off###Value", &enabled);
            }
            else if (binding.Slider)
            {
                const int steps = static_cast<int>(std::lround((option.Maximum - option.Minimum) / option.Step));
                int step = static_cast<int>(std::lround((next.*binding.Slider - option.Minimum) / option.Step));
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::SliderInt("##Value", &step, 0, steps, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput))
                {
                    next.*binding.Slider = std::clamp(option.Minimum + step * option.Step, option.Minimum, option.Maximum);
                    isChanged = true;
                }
                ImGui::Text("%.0f%%", next.*binding.Slider * 100.0f);
            }
            else if (binding.Choice)
            {
                int& value = next.*binding.Choice;
                const std::string label = value < 0 ? "Stage default" : PreferenceText(texts, binding.Choices[value]);
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::BeginCombo("##Value", label.c_str()))
                {
                    int maximum = static_cast<int>(option.Maximum);
                    if (binding.Choice == &PlayerPreferencesData::Resolution)
                    {
                        maximum = preferences.GetMaxResolution();
                    }
                    const int minimum = static_cast<int>(option.Minimum);
                    for (int i = minimum; i <= maximum; ++i)
                    {
                        const std::string choice = PreferenceText(texts, binding.Choices[i]);
                        if (ImGui::Selectable(choice.c_str(), i == value))
                        {
                            value = i;
                            isChanged = true;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            if (ImGui::SmallButton("Reset"))
            {
                PlayerPreferences::SetValue(next, binding, PlayerPreferences::GetValue(defaults, binding));
                isChanged = true;
            }
            ImGui::PopID();
        }
        if (!isChanged) return;
        std::string error;
        if (page != PreferencePage::Controls)
        {
            s_Message.clear();
        }
        if (!PlayerPreferences::Validate(next, preferences.GetOptions(), error))
        {
            s_Message = error;
            return;
        }
        if (next.WindowMode != current.WindowMode || next.Resolution != current.Resolution)
        {
            preferences.RequestDisplaySettings(next);
        }
        else if (preferences.Change(next))
        {
            preferences.SaveIfDirty();
        }
        else
        {
            s_Message = "Could not apply player preferences.";
        }
    }

    // プレイヤーの設定と開発用カメラは、ゲーム設定の一括保存に含めない。
    void DrawPreferenceWindows(Game& game)
    {
        using Panel = ImGui_ToolLayout::Panel;
        bool& isPlayerOpen = ImGui_ToolLayout::GetOpenState(Panel::PlayerPreferences);
        if (isPlayerOpen)
        {
            ImGui::SetNextWindowSize(ImVec2(380.0f, 500.0f), ImGuiCond_FirstUseEver);
            if (ImGui::Begin(ImGui_ToolLayout::GetName(Panel::PlayerPreferences), &isPlayerOpen, ImGuiWindowFlags_HorizontalScrollbar))
            {
                static PreferencePage s_PageChoice = PreferencePage::Camera;
                constexpr const char* kLabels[] = {"Camera controls", "Audio", "Display", "Controls"};
                static_assert(std::size(kLabels) == static_cast<size_t>(PreferencePage::Count));
                int page = static_cast<int>(s_PageChoice);
                ImGui::TextUnformatted("Player preferences (ESC)");
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::Combo("##PreferencePage", &page, kLabels, IM_ARRAYSIZE(kLabels)))
                {
                    s_PageChoice = static_cast<PreferencePage>(page);
                }
                if (ImGui::BeginChild(kLabels[page], ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
                {
                    DrawPreferences(game, s_PageChoice);
                }
                ImGui::EndChild();
            }
            ImGui::End();
        }

        bool& isEditorOpen = ImGui_ToolLayout::GetOpenState(Panel::EditorPreferences);
        if (isEditorOpen)
        {
            ImGui::SetNextWindowSize(ImVec2(380.0f, 360.0f), ImGuiCond_FirstUseEver);
            if (ImGui::Begin(ImGui_ToolLayout::GetName(Panel::EditorPreferences), &isEditorOpen, ImGuiWindowFlags_HorizontalScrollbar))
            {
                ImGui_SettingsBar::PushFieldWidth();
                ImGui_CameraDebug::DrawEditorCamera();
                ImGui::PopItemWidth();
            }
            ImGui::End();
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
        s_HasMatch = true;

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
        s_HasMatch = true;

        const std::string text = std::string(label) + (isModified ? " *" : "") + "###" + label;
        const bool isPressed = ImGui::Selectable(text.c_str());
        ImGui::SetItemTooltip("%s", tooltip);
        return isPressed;
    }

    void DrawPageList(SceneEditor& editor)
    {
        if (Category("Player"))
        {
            PageItem(Page::JustEvade, "Just Evade", "lucian dash evade slow motion detection radius time scale invincibility shake character relative target axis angle ratio ripple radial blur clone afterimage warp slash roll camera fov hit stop", IsEvadeModified());
            PageItem(Page::LucianFootsteps, "Footsteps & foot IK", "lucian foot contact effect landing dash dust ik sole pelvis",
                ImGui_LucianSettings::IsCombatModified());
            PageItem(Page::LucianAppearance, "Appearance", "lucian look face sdf shadow dither fade outline",
                editor.IsLucianModified());
            PageItem(Page::SwordTrail, "Sword trail", "sword trail refraction distortion brightness", ImGui_LucianSettings::IsSwordTrailModified());
            PageItem(Page::SecondaryMotion, "Secondary motion", "run lean drone hover hang sway ear spring skirt cloth",
                ImGui_LucianSettings::IsSecondaryMotionModified());
            if (LinkItem("Actions -> Editor", "lucian action editor attack combo event camera shot face expression wink",
                "Open Action Editor > Actions.", editor.GetCharacterSettingsEditor().IsActionSettingsModified))
            {
                ImGui_LucianAnimationEditor::Open(ImGui_LucianAnimationEditor::Tab::Actions);
            }
            if (LinkItem("Animations -> Editor", "lucian action editor clip loop foot ik",
                "Open Action Editor > Animations.", editor.GetCharacterSettingsEditor().IsAnimationDefinitionsModified))
            {
                ImGui_LucianAnimationEditor::Open(ImGui_LucianAnimationEditor::Tab::Animations);
            }
            if (LinkItem("Blends -> Editor", "lucian action editor animation transition pair ratio",
                "Open Action Editor > Blends.", editor.IsAnimationModified()))
            {
                ImGui_LucianAnimationEditor::Open(ImGui_LucianAnimationEditor::Tab::Blends);
            }
            ImGui::TreePop();
        }
        if (Category("Drone"))
        {
            PageItem(Page::Drone, "Bullet distance fade", "drone bullet camera fade dither", editor.IsDroneBulletCameraModified());
            ImGui::TreePop();
        }
        if (Category("Enemies"))
        {
            PageItem(Page::EnemyMelee, "Melee robot",
                "return home arrival progress stuck chase enemy robot melee health body walk speed detection range stop distance electric attack discharge charge damage knockback",
                ImGui_CombatSettings::IsEnemyMeleeModified());
            PageItem(Page::EnemyRanged, "Ranged robot",
                "return home arrival progress stuck chase enemy robot ranged health body walk retreat speed detection range shooting attack range cooldown aim muzzle pattern damage",
                ImGui_CombatSettings::IsEnemyRangedModified());
            PageItem(Page::EnemyFlying, "Flying robot",
                "return home arrival progress stuck chase enemy robot flying drone hover height tilt health body shooting attack range retreat cooldown pattern damage",
                ImGui_CombatSettings::IsEnemyFlyingModified());
            PageItem(Page::EnemyBoss, "Boss",
                "return home arrival progress stuck chase enemy robot boss health body model scale size stagger rest electric attack discharge shooting pattern damage",
                ImGui_CombatSettings::IsEnemyBossModified());
            PageItem(Page::EnemyAnimations, "Enemy animations (all robots)",
                "enemy robot animation clip file loop playback speed blend event shoot damage death",
                ImGui_CombatSettings::IsEnemyAnimationsModified());
            ImGui::TreePop();
        }
        if (Category("Combat"))
        {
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
            ImGui::TreePop();
        }
        if (Category("Camera"))
        {
            PageItem(Page::CameraShots, "Camera Shots", "camera shot preset action event framing fov preview roll warp slash focus", AreShotsModified());
            PageItem(Page::LockOnCamera, "Lock-on camera", "lock on target framing arm acquire release distance assist look up drone",
                ImGui_LucianSettings::IsCombatModified());
            PageItem(Page::CameraAutoTurn, "Auto turn", "camera auto turn rotate follow behind move direction speed delay yaw",
                s_IsGameplayCameraModified);
            PageItem(Page::CameraOcclusion, "Occlusion fade",
                "camera occlusion fade opacity transparent wall block see through", s_IsGameplayCameraModified);
            ImGui::TreePop();
        }
        if (Category("Rendering"))
        {
            PageItem(Page::Rendering, "Shadows & post-processing",
                "rendering shadow csm bloom tone mapping exposure color grading contrast saturation fxaa anti aliasing",
                editor.IsRenderingModified() || editor.IsOutlineModified());
            PageItem(Page::Outlines, "Object outlines", "outline edge line width color sword drone",
                editor.IsRenderingModified() || editor.IsOutlineModified());
            if (LinkItem("Particles -> Editor",
                "particle effect vfx emitter lifetime scale color fade velocity drag texture atlas mesh reload preview play dash shock spark fire smoke electric explosion new rename",
                "Opens the Particle Effects window (create effects, add or remove emitters, tune values).",
                ImGui_ParticleEffects::IsModified()))
            {
                ImGui_ParticleEffects::Open();
            }
            if (LinkItem("Combat HUD -> UI", "health bar hp gauge combo layout color opacity game ui",
                "Open the combat HUD during gameplay. It saves separately.", ImGui_CombatHUD::IsModified()))
            {
                constexpr auto kPanel = ImGui_ToolLayout::Panel::UI;
                ImGui_ToolLayout::GetOpenState(kPanel) = true;
                ImGui::SetWindowFocus(ImGui_ToolLayout::GetName(kPanel));
            }
            PageItem(Page::Footprints, "Sand footprints", "footprint sand trail track dent depth rim darken", s_IsFootprintsModified);
            PageItem(Page::SceneTransition, "Scene transitions", "scene change fade black transition loading enter leave stage title result", s_IsTransitionModified);
            ImGui::TreePop();
        }
    }

    // ----- ゲーム設定の一括保存 -----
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
            items.push_back({"Footsteps, lock-on camera & hit invincibility (lucian.json)", ImGui_LucianSettings::SaveCombat});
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
        if (IsEvadeModified()) items.push_back({"Just Evade", SaveJustEvade});
        if (s_IsShotModified) items.push_back({"Camera Shots", [&editor, &game](std::string& m) { return SaveCameraShots(editor, game, m); }});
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
        return items;
    }

    void DrawUnsavedBar(SceneEditor& editor, Game& game)
    {
        std::vector<ImGui_GameSettings::UnsavedItem> items = CollectUnsaved(editor, game);
        if (items.empty())
        {
            ImGui::TextDisabled("No pending game settings.");
            return;
        }
        std::string names;
        for (const ImGui_GameSettings::UnsavedItem& item : items)
        {
            names += (names.empty() ? "" : ", ") + item.Label;
        }
        if (ImGui::Button("Save game settings"))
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
                ? "Saved listed game settings. Restart the stage for enemy settings."
                : "Some settings were not saved:\n" + failures);
        }
        ImGui::SetItemTooltip("Only the shared settings listed here. Stage, cutscenes, particles, actions and HUD save separately.");
        ImGui_SettingsBar::SameLineIfFits("Unsaved (00):");
        ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "Unsaved (%d):", static_cast<int>(items.size()));
        ImGui::TextWrapped("%s", names.c_str());
    }

    void DrawPage(SceneEditor& editor, Game& game)
    {
        switch (s_Page)
        {
        case Page::None: ImGui::TextDisabled("Choose a game settings page."); break;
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
        case Page::JustEvade: DrawJustEvade(editor, game); break;
        case Page::Drone: ImGui_LucianSettings::DrawDrone(editor); break;
        case Page::LockOnCamera: ImGui_LucianSettings::DrawCombat(editor, FindPlayer(game), ImGui_LucianSettings::CombatPage::LockOn); break;
        case Page::CameraShots: DrawCameraShots(editor, game); break;
        case Page::CameraAutoTurn: DrawGameplayCamera(editor, game, Page::CameraAutoTurn); break;
        case Page::CameraOcclusion: DrawGameplayCamera(editor, game, Page::CameraOcclusion); break;
        case Page::Rendering: DrawRendering(editor, game, false); break;
        case Page::Outlines: DrawRendering(editor, game, true); break;
        case Page::Footprints: DrawFootprints(editor, game); break;
        case Page::SceneTransition: DrawSceneTransition(editor); break;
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
        s_Filter.Clear();
        s_Page = page;
    }
}

void ImGui_GameSettings::OpenCameraShot(const std::string& name)
{
    s_ShotToEdit = name;
    Open(Page::CameraShots);
}

void ImGui_GameSettings::FocusOutline(SceneObjectType type)
{
    s_OutlineFocus = static_cast<int>(type);
    Open(Page::Outlines);
}

// ===== 毎フレーム =====

void ImGui_GameSettings::Draw(SceneEditor& editor, Game& game)
{
    DrawPreferenceWindows(game);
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
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::GameSettings), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::TextUnformatted("Shared across stages");
        if (editor.HasDefinition())
        {
            ImGui_SettingsBar::SameLineIfFits("Back to Inspector");
            if (ImGui::SmallButton("Back to Inspector"))
            {
                ImGui_SceneEditor::FocusInspector();
            }
            ImGui::SetItemTooltip("Show the current stage selection. Unsaved changes stay in their own windows.");
        }
        DrawUnsavedBar(editor, game);
        ImGui::Separator();
        ImGui_SettingsBar::Search(s_Filter, "Search settings...", s_HasMatch, "No matching settings.");
        ImGui::SetItemTooltip("Filters by name and by the settings each page contains (e.g. shadow, outline, drone).");
        const bool isStacked = ImGui::GetContentRegionAvail().x < 540.0f;
        const float listHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.36f, 80.0f, 180.0f);
        if (!isStacked)
        {
            ImGui::SetNextWindowSizeConstraints(ImVec2(150.0f, 0.0f), ImVec2(ImGui::GetContentRegionAvail().x - 280.0f, FLT_MAX));
        }
        const bool isListVisible = isStacked
            ? ImGui::BeginChild("PagesCompact", ImVec2(0.0f, listHeight), ImGuiChildFlags_Border, ImGuiWindowFlags_HorizontalScrollbar)
            : ImGui::BeginChild("Pages", ImVec2(230.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_ResizeX, ImGuiWindowFlags_HorizontalScrollbar);
        if (isListVisible)
        {
            s_HasMatch = false;
            DrawPageList(editor);
        }
        ImGui::EndChild();
        if (!isStacked)
        {
            ImGui::SameLine();
        }
        // 別の頁でスクロールした位置を引き継がない。
        ImGui::PushID(static_cast<int>(s_Page));
        if (ImGui::BeginChild("Page", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
        {
            ImGui_SettingsBar::PushFieldWidth();
            if (!editor.GetMessage().empty())
            {
                ImGui::Separator();
                ImGui::TextWrapped("%s", editor.GetMessage().c_str());
            }
            DrawPage(editor, game);
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::End();
}
