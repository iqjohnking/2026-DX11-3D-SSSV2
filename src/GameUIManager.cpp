#include "GameUIManager.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include "GameUISettingsLoader.h"
#include "Renderer.h"

bool GameUIManager::Initialize(std::string& error)
{
    m_ActionHintsFailureReported = false;
    m_HealthFailureReported = false;
    GameUISettings settings;
    if (!GameUISettingsLoader::Load(settings, error) || !m_ActionHintsUI.Initialize(error) || !m_LockOnUI.Initialize(settings.LockOn, error)) return false;
    m_HealthUI.Initialize(settings.Health);
    m_ReferenceSize = {settings.ReferenceWidth, settings.ReferenceHeight};
    return true;
}

void GameUIManager::Draw(Renderer& renderer, const Camera& camera, const InputActions& input, const GameUIState& state)
{
    if (m_ReferenceSize.x <= 0.0f || m_ReferenceSize.y <= 0.0f) return;
    const float scale = std::min(static_cast<float>(renderer.GetWidth()) / m_ReferenceSize.x, static_cast<float>(renderer.GetHeight()) / m_ReferenceSize.y);
    if (!std::isfinite(scale) || scale <= 0.0f) return;
    if (state.LockOnPosition) m_LockOnUI.Draw(renderer, camera, *state.LockOnPosition, scale);
    if (!m_HealthUI.Draw(renderer, state.Health, state.MaxHealth, scale) && !m_HealthFailureReported)
    {
        OutputDebugStringA("Health UI could not be drawn.\n");
        m_HealthFailureReported = true;
    }
    // 補助表示の失敗でフレームを中断せず、同じ記録を毎フレーム出さない。
    if (!m_ActionHintsUI.Draw(renderer, input, state.ActionHints) && !m_ActionHintsFailureReported)
    {
        OutputDebugStringA("Action hints could not be drawn.\n");
        m_ActionHintsFailureReported = true;
    }
}
