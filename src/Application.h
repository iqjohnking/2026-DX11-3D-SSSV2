#pragma once

#include <Windows.h>
#include <memory>

class Game;
#if defined(_DEBUG)
class DebugManager;
#endif
class InputManager;

// Windows の設定、メッセージ処理、主ループを担当する。
class Application final
{
public:
    int Run(HINSTANCE instance, int showCommand);

private:
    HWND CreateAppWindow(HINSTANCE instance);
    int MainLoop();
    bool ToggleFullscreen();
    void UpdateMouseCapture(bool enabled);
    void UpdateWindowForDpi(const RECT& suggested);
    void ReportFailure(const wchar_t* text, HRESULT error = E_FAIL);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    HWND m_Window = nullptr;
    RECT m_WindowedRectangle{};
    bool m_Fullscreen = false;
    bool m_MouseCaptured = false;
    bool m_ConfirmingClose = false;
    bool m_ResetFrameClock = false;
    bool m_Failed = false;
    std::shared_ptr<Game> m_Game;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
};
