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

void GameUIManager::DrawMeleeWarning(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress, float scale)
{
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    const std::optional<DirectX::SimpleMath::Vector2> screen = camera.ProjectToScreen(position, width, height);
    if (!screen) return;

    progress = std::clamp(progress, 0.0f, 1.0f);
    // 出始めは小さく見せ、画面の端まで伸ばす。線は予告の中間で最も太くなる。
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    const float startLength = m_MeleeWarningSettings.StartLength * scale;
    const float length = std::lerp(startLength, std::max(width, height), eased);
    // 最初は四枚の中心を重ね、内側の端を指定距離まで外へずらす。
    const float innerEdge = std::lerp(-0.5f * startLength, m_MeleeWarningSettings.OutwardOffset * scale, eased);
    const float centerOffset = innerEdge + 0.5f * length;
    const float pulse = 4.0f * progress * (1.0f - progress);
    const float thickness = std::lerp(m_MeleeWarningSettings.ThinThickness, m_MeleeWarningSettings.PeakThickness, pulse) * scale;
    // 最後の 4 分の 1 で消える。
    const float alpha = m_MeleeWarningSettings.Opacity * std::min(1.0f, (1.0f - progress) * 4.0f);
    if (!m_MeleeWarningLine.SetSize({length, thickness}) || !m_MeleeWarningLine.SetColor({1.0f, 1.0f, 1.0f, alpha})) return;

    Transform& transform = m_MeleeWarningLine.GetTransform();
    const auto drawArm = [&](float offsetX, float offsetY, float angle)
    {
        transform.SetPosition({screen->x + offsetX, screen->y + offsetY, 0.0f});
        transform.SetRotation({0.0f, 0.0f, angle});
        m_MeleeWarningLine.Draw();
    };
    drawArm(centerOffset, 0.0f, 0.0f);
    drawArm(-centerOffset, 0.0f, DirectX::XM_PI);
    drawArm(0.0f, centerOffset, DirectX::XM_PIDIV2);
    drawArm(0.0f, -centerOffset, -DirectX::XM_PIDIV2);
}

bool GameUIManager::Initialize(const UiTextData& texts, std::string& error)
{
    m_IsActionHintsFailureReported = false;
    m_IsHealthFailureReported = false;
    GameUISettings settings;
    if (!GameUISettingsLoader::Load(settings, error) || !m_ActionHintsUI.Initialize(error) || !m_LockOnUI.Initialize(settings.LockOn, error) ||
        !m_MeleeWarningLine.Initialize("assets/texture/ui/melee_warning_line.png", error)) return false;

    ApplySettings(settings, texts);
    return true;
}

#if defined(_DEBUG)
bool GameUIManager::ApplyEditorSettings(const GameUISettings& settings, const UiTextData& texts, std::string& error)
{
    if (!m_LockOnUI.ApplyEditorSettings(settings.LockOn, error)) return false;
    ApplySettings(settings, texts);
    return true;
}
#endif

void GameUIManager::ApplySettings(const GameUISettings& settings, const UiTextData& texts)
{
    m_HealthUI.Initialize(settings.Health, texts.GetText(UiTextId::HudHealthLabel));
    m_MeleeWarningSettings = settings.MeleeWarning;
    m_VictorySettings = settings.Victory;
    m_GameOverSettings = settings.GameOver;
    m_JustEvadeSettings = settings.JustEvade;
    m_ReferenceSize = {settings.ReferenceWidth, settings.ReferenceHeight};
}

void GameUIManager::Update(float deltaTime, std::uint64_t lockOnTargetId)
{
    m_LockOnUI.Update(deltaTime, lockOnTargetId);
}

void GameUIManager::Draw(Renderer& renderer, const Camera& camera, GamepadIcons& icons, const GameUIState& state)
{
    if (m_ReferenceSize.x <= 0.0f || m_ReferenceSize.y <= 0.0f) return;

    const float scale = std::min(static_cast<float>(renderer.GetWidth()) / m_ReferenceSize.x, static_cast<float>(renderer.GetHeight()) / m_ReferenceSize.y);
    if (!std::isfinite(scale) || scale <= 0.0f) return;

    if (state.IsVictoryVisible)
    {
        TextRenderer* text = renderer.GetTextRenderer();
        if (!text) return;

        TextStyle style;
        style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
        style.Weight = DWRITE_FONT_WEIGHT_BOLD;
        style.Size = m_VictorySettings.FontSize * scale;
        style.Color = {m_VictorySettings.Color.x, m_VictorySettings.Color.y, m_VictorySettings.Color.z, m_VictorySettings.Color.w};
        if (SUCCEEDED(text->SetFont(style)))
        {
            text->DrawStringUtf8(m_VictorySettings.Text, {0.0f, renderer.GetHeight() * m_VictorySettings.TopRatio}, true);
        }
        if (state.IsVictoryConfirmVisible)
        {
            style.Size = m_VictorySettings.ConfirmFontSize * scale;
            std::wstring confirmText;
            if (SUCCEEDED(TextRenderer::ConvertUtf8(m_VictorySettings.ConfirmText, confirmText)))
            {
                const GamepadPrompt prompt{confirmText, GamepadControl::FaceDown};
                icons.DrawPrompts(*text, style, std::span<const GamepadPrompt>(&prompt, 1),
                    {0.0f, renderer.GetHeight() * m_VictorySettings.ConfirmTopRatio},
                    {static_cast<float>(renderer.GetWidth()), style.Size}, true);
            }
        }
        return;
    }
    if (state.IsGameOverVisible)
    {
        TextRenderer* text = renderer.GetTextRenderer();
        if (!text) return;

        const float height = static_cast<float>(renderer.GetHeight());
        const auto drawLine = [&](const std::string& line, float size, const DirectX::SimpleMath::Color& color, float topRatio)
        {
            TextStyle style;
            style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            style.Weight = DWRITE_FONT_WEIGHT_BOLD;
            style.Size = size * scale;
            style.Color = {color.x, color.y, color.z, color.w};
            if (SUCCEEDED(text->SetFont(style)))
            {
                text->DrawStringUtf8(line, {0.0f, height * topRatio}, true);
            }
        };
        const GameOverUISettings& gameOver = m_GameOverSettings;
        drawLine(gameOver.Text, gameOver.FontSize, gameOver.Color, gameOver.TopRatio);
        drawLine(gameOver.RetryText, gameOver.ItemFontSize,
            state.IsGameOverRetrySelected ? gameOver.SelectedItemColor : gameOver.ItemColor, gameOver.ItemTopRatio);
        drawLine(gameOver.TitleText, gameOver.ItemFontSize,
            state.IsGameOverRetrySelected ? gameOver.ItemColor : gameOver.SelectedItemColor,
            gameOver.ItemTopRatio + gameOver.ItemSpacingRatio);
        return;
    }
    // HUD より奥に見せるため最初に描く。
    if (state.MeleeWarningPosition)
    {
        DrawMeleeWarning(renderer, camera, *state.MeleeWarningPosition, state.MeleeWarningProgress, scale);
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
    if (!m_HealthUI.Draw(renderer, state.Health, state.MaxHealth, scale) && !m_IsHealthFailureReported)
    {
        OutputDebugStringA("Health UI could not be drawn.\n");
        m_IsHealthFailureReported = true;
    }
    // 補助表示の失敗でフレームを中断せず、同じ記録を毎フレーム出さない。
    if (!m_ActionHintsUI.Draw(renderer, icons, state.ActionHints) && !m_IsActionHintsFailureReported)
    {
        OutputDebugStringA("Action hints could not be drawn.\n");
        m_IsActionHintsFailureReported = true;
    }
    if (state.IsJustEvadeMessageVisible)
    {
        if (TextRenderer* text = renderer.GetTextRenderer())
        {
            TextStyle style;
            style.Size = m_JustEvadeSettings.FontSize;
            style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
            if (SUCCEEDED(text->SetFont(style)))
            {
                const float width = static_cast<float>(renderer.GetWidth());
                const float top = static_cast<float>(renderer.GetHeight()) * m_JustEvadeSettings.TopRatio;
                text->DrawStringInBox(L"ジャスト回避", {0.0f, top}, {width, style.Size * 2.0f}, true);
            }
        }
    }
}
