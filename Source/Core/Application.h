#pragma once

#include <Windows.h>
#include <memory>
#include <string>

class Game;
struct PlayerPreferencesData;
#if defined(_DEBUG)
class DebugManager;
#endif
class InputManager;
class PlayerPreferencesController;

/// Windows の設定、メッセージ処理、主ループを担当する。
class Application final
{
public:
    /// ウィンドウとゲームを初期化し、終了までメインループを実行する。
    /// @return 起動に失敗したときは EXIT_FAILURE。それ以外はメインループの終了コード。
    int Run(HINSTANCE instance, int showCommand);

private:
    HWND CreateAppWindow(HINSTANCE instance);
    int MainLoop();
    bool ApplyPendingDisplaySettings(PlayerPreferencesController& preferences);
    bool ToggleFullscreen();
    bool ApplyDisplaySettings(const PlayerPreferencesData& preferences);
    void UpdateMouseCapture(bool isEnabled);
    void UpdateWindowForDpi(const RECT& suggested);
    void ReportFailure(const wchar_t* text, HRESULT error = E_FAIL, const std::string& detail = {});
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    HWND m_Window = nullptr;
    bool m_IsFullscreen = false;
    bool m_IsMouseCaptured = false;
    bool m_IsModalDialogOpen = false;
    bool m_IsFrameClockResetRequested = false;
    bool m_IsFailed = false;
    bool m_IsResizeFailed = false;
    HRESULT m_DisplayRestoreError = S_OK;
    HRESULT m_OutputResizeError = S_OK;
    bool m_HasAppliedDisplaySettings = false;
    bool m_HasTriedDisplayFallback = false;
    int m_AppliedResolution = 0;
    std::shared_ptr<Game> m_Game;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
};
