#include "Tools/Editor/ImGui_CombatHUD.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include "Camera/Camera.h"
#include "File/AssetPath.h"
#include "File/JsonData.h"
#include "File/JsonFile.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"
#include "UI/HUD/GameUIManager.h"
#include "UI/HUD/GameUISettingsLoader.h"

namespace
{
    enum Section { Health, LockOn, Warning, JustEvade, Victory, GameOver, Count };
    constexpr std::array<const char*, Count> kLabels{"Health", "Lock-on", "Counter warning", "Just evade", "Victory", "Game over"};
    constexpr std::array<const char*, Count> kKeys{"health", "lockOn", "counterWarning", "justEvade", "victory", "gameOver"};
    // 再生の長さ。実際の予告秒数は各敵人の攻撃設定にあり、ここでは見た目の確認だけに使う。
    constexpr float kWarningPreviewSeconds = 0.3f;

    // ----- 編集稿 -----
    nlohmann::ordered_json s_Draft;
    nlohmann::ordered_json s_Saved;
    std::string s_Error;
    bool s_HasLoaded = false;
    int s_Section = Warning;

    // ----- プレビュー -----
    bool s_IsPreviewEnabled = false;
    bool s_IsRetrySelected = true;
    int s_PreviewHealth = 50;
    float s_LockOnProgress = 1.0f;
    float s_WarningProgress = 0.0f;
    bool s_IsParryWarningPreviewed = false;
    double s_ReplayStart = -1.0;

    int ResizeText(ImGuiInputTextCallbackData* data)
    {
        std::string& value = *static_cast<std::string*>(data->UserData);
        value.resize(data->BufTextLen);
        data->Buf = value.data();
        return 0;
    }

    bool EditValue(const char* label, std::string_view key, nlohmann::ordered_json& field)
    {
        if (field.is_string())
        {
            std::string& value = field.get_ref<std::string&>();
            return ImGui::InputText(label, value.data(), value.capacity() + 1, ImGuiInputTextFlags_CallbackResize, ResizeText, &value);
        }
        if (field.is_array())
        {
            std::array<float, 4> color = field.get<std::array<float, 4>>();
            if (!ImGui::ColorEdit4(label, color.data())) return false;
            field = JsonData::Numbers(DirectX::SimpleMath::Color(color.data()));
            return true;
        }
        float value = field.get<float>();
        if (key == "opacity")
        {
            if (!ImGui::SliderFloat(label, &value, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) return false;
            field = JsonData::Number(value);
            return true;
        }
        const bool isRatio = key.ends_with("Ratio");
        const bool isFine = isRatio || key.ends_with("Seconds");
        const float speed = isFine ? 0.005f : 0.25f;
        if (!ImGui::DragFloat(label, &value, speed)) return false;
        field = JsonData::Number(value);
        return true;
    }

    bool EditField(const char* key, nlohmann::ordered_json& field)
    {
        std::string title;
        for (char c : std::string_view(key))
        {
            if (!title.empty() && c >= 'A' && c <= 'Z')
            {
                title += ' ';
            }
            if (title.empty() && c >= 'a' && c <= 'z')
            {
                c = static_cast<char>(c - 'a' + 'A');
            }
            title += c;
        }
        ImGui::PushID(key);
        ImGui::TextWrapped("%s", title.c_str());
        ImGui::SetNextItemWidth(-1.0f);
        const bool isChanged = EditValue("##Value", key, field);
        ImGui::PopID();
        return isChanged;
    }

    bool Apply(const nlohmann::ordered_json& document, GameUIManager& hud, const UiTextData& texts)
    {
        const GameUISettings settings = GameUISettingsLoader::Decode(document);
        s_Error.clear();
        return hud.ApplyEditorSettings(settings, texts, s_Error);
    }

    void Reload(GameUIManager& hud, const UiTextData& texts)
    {
        nlohmann::ordered_json document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(GameUISettingsLoader::kPath));
        if (Apply(document, hud, texts))
        {
            // 旧設定にも、ゲームで使う初期値のスライダーを表示する。
            if (!document.at("counterWarning").contains("opacity"))
            {
                document.at("counterWarning")["opacity"] = CounterWarningUISettings{}.Opacity;
            }
            s_Saved = document;
            s_Draft = std::move(document);
        }
    }
}

// ===== 開始 =====

void ImGui_CombatHUD::BeginScene(GameUIManager& hud, const UiTextData& texts)
{
    s_IsPreviewEnabled = false;
    s_ReplayStart = -1.0;
    s_Error.clear();
    if (!IsModified())
    {
        // 編集していなければ、次に窓を開いたときに HUD と同じファイルを読み直す。
        s_HasLoaded = false;
        return;
    }
    try
    {
        Apply(s_Draft, hud, texts);
    }
    catch (const std::exception& exception)
    {
        s_Error = exception.what();
    }
}

// ===== 毎フレーム =====

void ImGui_CombatHUD::Draw(GameUIManager& hud, const UiTextData& texts, const Camera& camera, GameUIState& state)
{
    constexpr ImGui_ToolLayout::Panel kPanel = ImGui_ToolLayout::Panel::UI;
    bool& isOpen = ImGui_ToolLayout::GetOpenState(kPanel);
    if (!isOpen) return;
    if (!ImGui::Begin(ImGui_ToolLayout::GetName(kPanel), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted("Combat HUD");
    try
    {
        if (!s_HasLoaded)
        {
            s_HasLoaded = true;
            Reload(hud, texts);
        }
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("CombatHUD", "All stages", GameUISettingsLoader::kPath, ImGui_SettingsBar::kLive, IsModified());
        if (action == ImGui_SettingsBar::Action::Reload)
        {
            Reload(hud, texts);
        }
        else if (action == ImGui_SettingsBar::Action::Save && !s_Draft.is_null() && Apply(s_Draft, hud, texts))
        {
            JsonFile::Save(AssetPath::ResolveFilePath(GameUISettingsLoader::kPath), s_Draft);
            s_Saved = s_Draft;
        }
        if (!s_Draft.is_null())
        {
            if (ImGui::Combo("Element", &s_Section, kLabels.data(), Count))
            {
                s_IsPreviewEnabled = false;
                s_ReplayStart = -1.0;
            }
            bool isChanged = false;
            if (ImGui::TreeNode("Reference resolution"))
            {
                isChanged |= EditField("referenceWidth", s_Draft.at("referenceWidth"));
                isChanged |= EditField("referenceHeight", s_Draft.at("referenceHeight"));
                ImGui::TreePop();
            }
            ImGui::PushID(kKeys[s_Section]);
            for (const auto& [key, value] : s_Draft.at(kKeys[s_Section]).items())
            {
                isChanged |= EditField(key.c_str(), value);
            }
            ImGui::PopID();
            if (isChanged)
            {
                Apply(s_Draft, hud, texts);
            }
            ImGui::Separator();
            ImGui::Checkbox("Preview", &s_IsPreviewEnabled);
            if (s_Section == Health && ImGui::SliderInt("Preview HP", &s_PreviewHealth, 0, 100))
            {
                s_IsPreviewEnabled = true;
            }
            if (s_Section == LockOn && ImGui::SliderFloat("Lock progress", &s_LockOnProgress, 0.0f, 1.0f))
            {
                s_IsPreviewEnabled = true;
            }
            if (s_Section == Warning)
            {
                if (ImGui::Button("Replay"))
                {
                    s_IsPreviewEnabled = true;
                    s_ReplayStart = ImGui::GetTime();
                }
                if (ImGui::SliderFloat("Progress", &s_WarningProgress, 0.0f, 1.0f))
                {
                    s_IsPreviewEnabled = true;
                    s_ReplayStart = -1.0;
                }
                if (ImGui::RadioButton("Just evade", !s_IsParryWarningPreviewed))
                {
                    s_IsParryWarningPreviewed = false;
                    s_IsPreviewEnabled = true;
                }
                ImGui::SameLine();
                if (ImGui::RadioButton("Just parry", s_IsParryWarningPreviewed))
                {
                    s_IsParryWarningPreviewed = true;
                    s_IsPreviewEnabled = true;
                }
            }
            if (s_Section == GameOver)
            {
                ImGui::Checkbox("Select retry", &s_IsRetrySelected);
            }
        }
    }
    catch (const std::exception& exception)
    {
        s_Error = exception.what();
    }
    if (!s_Error.empty())
    {
        ImGui::TextWrapped("%s", s_Error.c_str());
    }
    ImGui::End();

    // 描画用のコピーだけを書き換え、操作や勝敗の状態には触れない。
    if (!isOpen || !s_IsPreviewEnabled) return;
    state.IsVictoryVisible = s_Section == Victory;
    state.IsVictoryConfirmVisible = state.IsVictoryVisible;
    state.IsGameOverVisible = s_Section == GameOver;
    if (state.IsGameOverVisible)
    {
        state.IsGameOverRetrySelected = s_IsRetrySelected;
    }
    if (s_Section == JustEvade)
    {
        state.IsJustEvadeMessageVisible = true;
    }
    if (s_Section == Health)
    {
        state.Health = s_PreviewHealth;
        state.MaxHealth = 100;
    }
    if (s_Section == LockOn)
    {
        state.LockOnPreviewProgress = s_LockOnProgress;
    }
    if (s_Section == Warning)
    {
        if (s_ReplayStart >= 0.0)
        {
            const float elapsed = static_cast<float>(ImGui::GetTime() - s_ReplayStart);
            s_WarningProgress = std::min(elapsed / kWarningPreviewSeconds, 1.0f);
            if (s_WarningProgress >= 1.0f)
            {
                s_ReplayStart = -1.0;
                s_IsPreviewEnabled = false;
            }
        }
        state.CounterWarningPosition = camera.GetTarget();
        state.CounterWarningProgress = s_WarningProgress;
        state.CounterWarningKind = s_IsParryWarningPreviewed ? CounterWarningType::JustParry : CounterWarningType::JustEvade;
    }
}

// ===== 状態 =====

bool ImGui_CombatHUD::IsModified()
{
    return s_Draft != s_Saved;
}
