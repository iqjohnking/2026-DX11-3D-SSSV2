#include "UI/HUD/GameUIManager.h"

#include <algorithm>
#include <cmath>

#include <Windows.h>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

#include "UI/Elements/GamepadIcons.h"
#include "UI/HUD/GameUISettingsLoader.h"
#include "UI/UiTextData.h"

// ===== 準備 =====

bool GameUIManager::Initialize(const UiTextData& texts, std::string& error)
{
    m_IsActionHintsFailureReported = false;
    m_IsHealthFailureReported = false;
    GameUISettings settings;
    if (!GameUISettingsLoader::Load(settings, error) || !m_ActionHintsUI.Initialize(error) || !m_LockOnUI.Initialize(settings.LockOn, error) ||
        !m_CounterWarningUI.Initialize(settings.CounterWarning, error) || !m_CutsceneSkipUI.Initialize(settings.CutsceneSkip, error) ||
        !m_DroneCooldownUI.Initialize(settings.DroneCooldown, error) || !m_MinimapUI.Initialize(settings.Minimap, error) ||
        !m_BannerUI.Initialize(settings.Banners, error)) return false;

    ApplySettings(settings, texts);
    return true;
}

#if defined(_DEBUG)
bool GameUIManager::ApplyEditorSettings(const GameUISettings& settings, const UiTextData& texts, std::string& error)
{
    if (!m_LockOnUI.ApplyEditorSettings(settings.LockOn, error) || !m_CutsceneSkipUI.Initialize(settings.CutsceneSkip, error) ||
        !m_DroneCooldownUI.Initialize(settings.DroneCooldown, error) || !m_MinimapUI.Initialize(settings.Minimap, error) ||
        !m_BannerUI.Initialize(settings.Banners, error)) return false;
    ApplySettings(settings, texts);
    return true;
}
#endif

// ===== 毎フレーム =====

void GameUIManager::Update(float deltaTime, std::uint64_t lockOnTargetId)
{
    m_LockOnUI.Update(deltaTime, lockOnTargetId);
}

void GameUIManager::Draw(Renderer& renderer, const Camera& camera, GamepadIcons& icons, const UiTextData& texts, const GameUIState& state)
{
    if (m_ReferenceSize.x <= 0.0f || m_ReferenceSize.y <= 0.0f) return;

    const float scale = std::min(static_cast<float>(renderer.GetWidth()) / m_ReferenceSize.x, static_cast<float>(renderer.GetHeight()) / m_ReferenceSize.y);
    if (!std::isfinite(scale) || scale <= 0.0f) return;

    // 文字は画像より手前に出るため、暗転中は HUD を描かない。
    if (state.SkipFadeAlpha > 0.0f)
    {
        m_CutsceneSkipUI.DrawFade(renderer, state.SkipFadeAlpha);
        return;
    }
    m_CutsceneSkipUI.DrawPrompt(renderer, icons, texts, scale, state.SkipPromptElapsed, state.IsSkipAllowed,
        state.SkipHoldProgress, state.SkipDeniedElapsed);
    if (!state.BannerName.empty())
    {
        m_BannerUI.Draw(renderer, state.BannerName, state.BannerElapsed, scale);
    }
    if (state.IsVictoryVisible)
    {
        m_VictoryUI.Draw(renderer, icons, texts, scale, state.IsVictoryConfirmVisible);
        return;
    }
    if (state.IsGameOverVisible)
    {
        m_GameOverUI.Draw(renderer, icons, texts, scale, state.IsGameOverRetrySelected);
        return;
    }
    if (state.IsHudHidden) return;

    // HUD より奥に見せるため最初に描く。
    if (state.CounterWarningPosition)
    {
        m_CounterWarningUI.Draw(renderer, camera, *state.CounterWarningPosition, state.CounterWarningProgress,
            state.CounterWarningKind, scale);
    }
#if defined(_DEBUG)
    if (state.LockOnPreviewProgress.has_value())
    {
        m_LockOnUI.DrawFrame(renderer, camera, camera.GetTarget(), *state.LockOnPreviewProgress, scale);
    }
    else
#endif
    {
        m_LockOnUI.Draw(renderer, camera, state.LockOnPosition, state.LockOnTargetId, state.LockOnCandidatePosition, scale);
    }
    if (state.DroneCooldownPosition)
    {
        m_DroneCooldownUI.Draw(renderer, camera, *state.DroneCooldownPosition, state.DroneCooldownRemainingSeconds,
            state.DroneCooldownRemainingRatio, scale);
    }
    if (state.Minimap)
    {
        m_MinimapUI.Draw(renderer, camera, *state.Minimap, scale);
    }
    if (!m_HealthUI.Draw(renderer, state.Health, state.MaxHealth, scale) && !m_IsHealthFailureReported)
    {
        OutputDebugStringA("Health UI could not be drawn.\n");
        m_IsHealthFailureReported = true;
    }
    // 補助表示の失敗でフレームを中断せず、同じ記録を毎フレーム出さない。
    if (!m_ActionHintsUI.Draw(renderer, icons, texts, state.ActionHints) && !m_IsActionHintsFailureReported)
    {
        OutputDebugStringA("Action hints could not be drawn.\n");
        m_IsActionHintsFailureReported = true;
    }
    const bool canCounter = std::ranges::any_of(state.ActionHints, [](const ActionHint& hint)
    {
        return hint.Id == ActionHintId::JustEvadeCounter || hint.Id == ActionHintId::JustEvadeWarp;
    });
    if (canCounter)
    {
        if (TextRenderer* text = renderer.GetTextRenderer())
        {
            const std::wstring& label = texts.GetText(UiTextId::HudJustEvadeCounterReady);
            TextStyle style;
            style.Size = m_JustEvadeSettings.FontSize * scale;
            style.Weight = DWRITE_FONT_WEIGHT_BOLD;
            style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            if (!label.empty() && SUCCEEDED(text->SetFont(style)))
            {
                const float width = static_cast<float>(renderer.GetWidth());
                const float height = static_cast<float>(renderer.GetHeight());
                const float boxHeight = style.Size * 2.0f;
                text->DrawStringInBox(label, {0.0f, (height - boxHeight) * 0.5f}, {width, boxHeight}, true);
            }
        }
    }
    if (state.IsJustEvadeMessageVisible)
    {
        if (TextRenderer* text = renderer.GetTextRenderer())
        {
            TextStyle style;
            style.Size = m_JustEvadeSettings.FontSize * scale;
            style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            if (SUCCEEDED(text->SetFont(style)))
            {
                const float width = static_cast<float>(renderer.GetWidth());
                const float top = static_cast<float>(renderer.GetHeight()) * m_JustEvadeSettings.TopRatio;
                text->DrawStringInBox(texts.GetText(UiTextId::HudJustEvade), {0.0f, top}, {width, style.Size * 2.0f}, true);
            }
        }
    }
}

// ===== 細部 =====

void GameUIManager::ApplySettings(const GameUISettings& settings, const UiTextData& texts)
{
    m_HealthUI.Initialize(settings.Health, texts.GetText(UiTextId::HudHealthLabel));
    m_CounterWarningUI.SetSettings(settings.CounterWarning);
    m_VictoryUI.Initialize(settings.Victory);
    m_GameOverUI.Initialize(settings.GameOver);
    m_JustEvadeSettings = settings.JustEvade;
    m_ReferenceSize = {settings.ReferenceWidth, settings.ReferenceHeight};
}
