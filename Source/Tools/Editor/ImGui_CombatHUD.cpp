#include "Tools/Editor/ImGui_CombatHUD.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <imgui.h>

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
        if (!m_HasLoaded)
        {
            m_HasLoaded = true;
            Reload(hud, texts);
        }
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("CombatHUD", "All stages", GameUISettingsLoader::kPath, ImGui_SettingsBar::kLive, m_Draft != m_Saved);
        if (action == ImGui_SettingsBar::Action::Reload)
        {
            Reload(hud, texts);
        }
        else if (action == ImGui_SettingsBar::Action::Save && !m_Draft.is_null() && Apply(m_Draft, hud, texts))
        {
            JsonFile::Save(AssetPath::ResolveFilePath(GameUISettingsLoader::kPath), m_Draft);
            m_Saved = m_Draft;
        }
        if (!m_Draft.is_null())
        {
            if (ImGui::Combo("Element", &m_Section, kLabels.data(), Count))
            {
                m_IsPreviewEnabled = false;
                m_ReplayStart = -1.0;
            }
            bool isChanged = false;
            if (ImGui::TreeNode("Reference resolution"))
            {
                isChanged |= EditField("referenceWidth", m_Draft.at("referenceWidth"));
                isChanged |= EditField("referenceHeight", m_Draft.at("referenceHeight"));
                ImGui::TreePop();
            }
            ImGui::PushID(kKeys[m_Section]);
            for (const auto& [key, value] : m_Draft.at(kKeys[m_Section]).items())
            {
                isChanged |= EditField(key.c_str(), value);
            }
            ImGui::PopID();
            if (isChanged)
            {
                Apply(m_Draft, hud, texts);
            }
            ImGui::Separator();
            ImGui::Checkbox("Preview", &m_IsPreviewEnabled);
            if (m_Section == Health && ImGui::SliderInt("Preview HP", &m_PreviewHealth, 0, 100))
            {
                m_IsPreviewEnabled = true;
            }
            if (m_Section == LockOn && ImGui::SliderFloat("Lock progress", &m_LockOnProgress, 0.0f, 1.0f))
            {
                m_IsPreviewEnabled = true;
            }
            if (m_Section == Warning)
            {
                if (ImGui::Button("Replay"))
                {
                    m_IsPreviewEnabled = true;
                    m_ReplayStart = ImGui::GetTime();
                }
                if (ImGui::SliderFloat("Progress", &m_WarningProgress, 0.0f, 1.0f))
                {
                    m_IsPreviewEnabled = true;
                    m_ReplayStart = -1.0;
                }
                if (ImGui::RadioButton("Just evade", !m_IsParryWarningPreviewed))
                {
                    m_IsParryWarningPreviewed = false;
                    m_IsPreviewEnabled = true;
                }
                ImGui::SameLine();
                if (ImGui::RadioButton("Just parry", m_IsParryWarningPreviewed))
                {
                    m_IsParryWarningPreviewed = true;
                    m_IsPreviewEnabled = true;
                }
            }
            if (m_Section == GameOver)
            {
                ImGui::Checkbox("Select retry", &m_IsRetrySelected);
            }
        }
    }
    catch (const std::exception& exception)
    {
        m_Error = exception.what();
    }
    if (!m_Error.empty())
    {
        ImGui::TextWrapped("%s", m_Error.c_str());
    }
    ImGui::End();

    // 描画用のコピーだけを書き換え、操作や勝敗の状態には触れない。
    if (!isOpen || !m_IsPreviewEnabled) return;
    state.IsVictoryVisible = m_Section == Victory;
    state.IsVictoryConfirmVisible = state.IsVictoryVisible;
    state.IsGameOverVisible = m_Section == GameOver;
    if (state.IsGameOverVisible)
    {
        state.IsGameOverRetrySelected = m_IsRetrySelected;
    }
    if (m_Section == JustEvade)
    {
        state.IsJustEvadeMessageVisible = true;
    }
    if (m_Section == Health)
    {
        state.Health = m_PreviewHealth;
        state.MaxHealth = 100;
    }
    if (m_Section == LockOn)
    {
        state.LockOnPreviewProgress = m_LockOnProgress;
    }
    if (m_Section == Warning)
    {
        if (m_ReplayStart >= 0.0)
        {
            const float elapsed = static_cast<float>(ImGui::GetTime() - m_ReplayStart);
            m_WarningProgress = std::min(elapsed / kWarningPreviewSeconds, 1.0f);
            if (m_WarningProgress >= 1.0f)
            {
                m_ReplayStart = -1.0;
                m_IsPreviewEnabled = false;
            }
        }
        state.CounterWarningPosition = camera.GetTarget();
        state.CounterWarningProgress = m_WarningProgress;
        state.CounterWarningKind = m_IsParryWarningPreviewed ? CounterWarningType::JustParry : CounterWarningType::JustEvade;
    }
}

// ===== 細部 =====

bool ImGui_CombatHUD::Apply(const nlohmann::ordered_json& document, GameUIManager& hud, const UiTextData& texts)
{
    const GameUISettings settings = GameUISettingsLoader::Decode(document);
    m_Error.clear();
    return hud.ApplyEditorSettings(settings, texts, m_Error);
}

void ImGui_CombatHUD::Reload(GameUIManager& hud, const UiTextData& texts)
{
    nlohmann::ordered_json document = JsonFile::LoadOrdered(AssetPath::ResolveFilePath(GameUISettingsLoader::kPath));
    if (Apply(document, hud, texts))
    {
        // 旧設定にも、ゲームで使う初期値のスライダーを表示する。
        if (!document.at("counterWarning").contains("opacity"))
        {
            document.at("counterWarning")["opacity"] = CounterWarningUISettings{}.Opacity;
        }
        m_Saved = document;
        m_Draft = std::move(document);
    }
}
