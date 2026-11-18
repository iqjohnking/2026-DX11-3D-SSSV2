#pragma once

#include <Windows.h>
#include <memory>
#include <string>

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
    void UpdateMouseCapture(bool isEnabled);
    void UpdateWindowForDpi(const RECT& suggested);
    void ReportFailure(const wchar_t* text, HRESULT error = E_FAIL, const std::string& detail = {});
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    HWND m_Window = nullptr;
    RECT m_WindowedRectangle{};
    bool m_IsFullscreen = false;
    bool m_IsMouseCaptured = false;
    bool m_IsModalDialogOpen = false;
    bool m_IsFrameClockResetRequested = false;
    bool m_IsFailed = false;
    std::shared_ptr<Game> m_Game;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
};
