#include "Cutscene/CutsceneSkipController.h"

#include <memory>

#include "Cutscene/CutsceneSystem.h"
#include "Input/InputActions.h"

// ===== 毎フレーム =====

bool CutsceneSkipController::Update(CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime)
{
    if (IsFading()) return UpdateFade(cutscenes, settings, realDeltaTime);

    UpdateHold(cutscenes, settings, realDeltaTime);
    return false;
}

// ===== 終了 =====

void CutsceneSkipController::ResetInput()
{
    m_IsInputArmed = false;
    m_HoldSeconds = 0.0f;
    m_IsPromptShown = false;
    m_DeniedElapsed.reset();
}

// ===== 細部 =====

bool CutsceneSkipController::UpdateFade(CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime)
{
    switch (m_Fade)
    {
    case Fade::Out:
        m_FadeProgress = std::min(1.0f, m_FadeProgress + realDeltaTime / settings.FadeOutSeconds);
        cutscenes.SetSkipFade(1.0f - m_FadeProgress);
        if (m_FadeProgress < 1.0f) break;

        m_Fade = Fade::Black;
        m_BlackSeconds = 0.0f;
        return cutscenes.Skip();
    case Fade::Black:
        m_BlackSeconds += realDeltaTime;
        if (m_BlackSeconds >= settings.BlackSeconds)
        {
            m_Fade = Fade::In;
        }
        break;
    case Fade::In:
        m_FadeProgress = std::max(0.0f, m_FadeProgress - realDeltaTime / settings.FadeInSeconds);
        if (m_FadeProgress <= 0.0f)
        {
            m_Fade = Fade::None;
        }
        break;
    case Fade::None:
        break;
    }
    return false;
}

void CutsceneSkipController::UpdateHold(const CutsceneSystem& cutscenes, const CutsceneSkipSettings& settings, float realDeltaTime)
{
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!cutscenes.IsPlaying() || !input)
    {
        ResetInput();
        return;
    }
    // ----- 提示 -----
    bool isAnyPressed = false;
    for (int action = static_cast<int>(InputAction::Pause); action < static_cast<int>(InputAction::Count); ++action)
    {
        isAnyPressed = isAnyPressed || input->IsPressed(static_cast<InputAction>(action));
    }
    if (isAnyPressed)
    {
        m_IsPromptShown = true;
        m_PromptElapsed = 0.0f;
    }
    else
    {
        m_PromptElapsed += realDeltaTime;
    }
    if (m_DeniedElapsed)
    {
        *m_DeniedElapsed += realDeltaTime;
    }
    // ----- 長押し -----
    const bool isSkipHeld = input->IsDown(InputAction::CutsceneSkip);
    m_IsInputArmed = m_IsInputArmed || !isSkipHeld;
    if (!cutscenes.CanSkip())
    {
        m_HoldSeconds = 0.0f;
        if (input->IsPressed(InputAction::CutsceneSkip))
        {
            m_DeniedElapsed = 0.0f;
        }
        return;
    }
    if (!m_IsInputArmed || !isSkipHeld)
    {
        m_HoldSeconds = 0.0f;
        return;
    }
    // 押している間は提示を消さない。
    m_PromptElapsed = 0.0f;
    m_HoldSeconds += realDeltaTime;
    if (m_HoldSeconds >= settings.HoldSeconds)
    {
        m_Fade = Fade::Out;
        m_FadeProgress = 0.0f;
    }
}
