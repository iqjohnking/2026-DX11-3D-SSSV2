#include "Application.h"

#include <chrono>
#include <cstdlib>
#include <imm.h>

#include "DebugManager.h"
#include "Game.h"
#include "InputManager.h"

// GPU ベンダーにも高性能アダプターの使用を通知する。
extern "C"
{
    __declspec(dllexport) DWORD NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace
{
constexpr wchar_t kWindowClass[] = L"DX11SSSV2Window";
constexpr wchar_t kWindowTitle[] = L"2026-DX11-3D-SSSV2";
constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr int kFullscreenWidth = 1920;
constexpr int kFullscreenHeight = 1080;
constexpr DWORD kWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
}

int Application::Run(HINSTANCE instance, int showCommand)
{
    m_Game = Game::GetInstance();
    m_InputManager = InputManager::GetInstance();
    m_DebugManager = DebugManager::GetInstance();
    m_Window = CreateAppWindow(instance);
    if (!m_Window)
    {
        MessageBoxW(nullptr, L"ウィンドウの作成に失敗しました。", kWindowTitle, MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    // このゲームでは文字を入力しないため、ウィンドウの IME を無効にする。
    ImmAssociateContextEx(m_Window, nullptr, 0);
    RECT client{};
    if (!GetClientRect(m_Window, &client) || FAILED(m_Game->Initialize(m_Window,
        static_cast<UINT>(client.right - client.left), static_cast<UINT>(client.bottom - client.top))))
    {
        MessageBoxW(m_Window, L"ゲームの初期化に失敗しました。", kWindowTitle, MB_OK | MB_ICONERROR);
        m_Game->Shutdown();
        DestroyWindow(m_Window);
        UnregisterClassW(kWindowClass, instance);
        return EXIT_FAILURE;
    }

    // 起動時に最大化を指定されても、固定サイズの通常ウィンドウで表示する。
    ShowWindow(m_Window, showCommand == SW_SHOWMINIMIZED ? SW_SHOWMINIMIZED : SW_SHOWNORMAL);
    const int exitCode = MainLoop();
    m_Game->Shutdown();
    if (IsWindow(m_Window))
        DestroyWindow(m_Window);
    UnregisterClassW(kWindowClass, instance);
    m_Window = nullptr;
    return exitCode;
}

HWND Application::CreateAppWindow(HINSTANCE instance)
{
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        SetProcessDPIAware();

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass))
        return nullptr;

    RECT rectangle{ 0, 0, kWindowWidth, kWindowHeight };
    if (!AdjustWindowRectExForDpi(&rectangle, kWindowStyle, FALSE, 0, GetDpiForSystem()))
    {
        UnregisterClassW(kWindowClass, instance);
        return nullptr;
    }
    HWND window = CreateWindowExW(0, kWindowClass, kWindowTitle, kWindowStyle,
        CW_USEDEFAULT, CW_USEDEFAULT, rectangle.right - rectangle.left, rectangle.bottom - rectangle.top,
        nullptr, nullptr, instance, this);
    if (!window)
        UnregisterClassW(kWindowClass, instance);
    return window;
}

int Application::MainLoop()
{
    MSG message{};
    auto previousTime = std::chrono::steady_clock::now();
    while (message.message != WM_QUIT)
    {
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        else if (IsIconic(m_Window))
        {
            WaitMessage();
            m_ResetFrameClock = true;
        }
        else
        {
            const auto currentTime = std::chrono::steady_clock::now();
            if (m_ResetFrameClock)
            {
                previousTime = currentTime;
                m_ResetFrameClock = false;
            }
            const float deltaTime = std::chrono::duration<float>(currentTime - previousTime).count();
            previousTime = currentTime;
            m_Game->Update(deltaTime);
            if (m_InputManager->IsKeyPressed(VK_F11) && !ToggleFullscreen())
                ReportFailure(L"画面モードの切り替えに失敗しました。");
            // Present の垂直同期を利用し、別の待機処理は追加しない。
            if (FAILED(m_Game->Draw()))
                ReportFailure(L"DX11 の描画に失敗しました。");
        }
    }
    return static_cast<int>(message.wParam);
}

bool Application::ToggleFullscreen()
{
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(m_Window, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;

    if (!m_Fullscreen && !GetWindowRect(m_Window, &m_WindowedRectangle))
        return false;
    m_Fullscreen = !m_Fullscreen;
    SetLastError(0);
    if (!SetWindowLongPtrW(m_Window, GWL_STYLE, m_Fullscreen ? WS_POPUP : kWindowStyle) && GetLastError())
        return false;

    RECT rectangle{ 0, 0, kWindowWidth, kWindowHeight };
    if (!m_Fullscreen && !AdjustWindowRectExForDpi(&rectangle, kWindowStyle, FALSE, 0, GetDpiForWindow(m_Window)))
        return false;
    const int x = m_Fullscreen ? monitor.rcMonitor.left : m_WindowedRectangle.left;
    const int y = m_Fullscreen ? monitor.rcMonitor.top : m_WindowedRectangle.top;
    const int width = m_Fullscreen ? kFullscreenWidth : rectangle.right - rectangle.left;
    const int height = m_Fullscreen ? kFullscreenHeight : rectangle.bottom - rectangle.top;
    m_ResetFrameClock = true;
    return SetWindowPos(m_Window, nullptr, x, y, width, height,
        SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED) != FALSE;
}

void Application::UpdateWindowForDpi(const RECT& suggested)
{
    RECT rectangle{ 0, 0, kWindowWidth, kWindowHeight };
    if (!m_Fullscreen && !AdjustWindowRectExForDpi(&rectangle, kWindowStyle, FALSE, 0, GetDpiForWindow(m_Window)))
    {
        ReportFailure(L"DPI の更新に失敗しました。");
        return;
    }
    const int width = m_Fullscreen ? kFullscreenWidth : rectangle.right - rectangle.left;
    const int height = m_Fullscreen ? kFullscreenHeight : rectangle.bottom - rectangle.top;
    if (!SetWindowPos(m_Window, nullptr, suggested.left, suggested.top, width, height,
        SWP_NOZORDER | SWP_NOACTIVATE))
        ReportFailure(L"ウィンドウサイズの更新に失敗しました。");
    m_ResetFrameClock = true;
}

void Application::ReportFailure(const wchar_t* text)
{
    MessageBoxW(m_Window, text, kWindowTitle, MB_OK | MB_ICONERROR);
    PostQuitMessage(EXIT_FAILURE);
}

LRESULT Application::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_ACTIVATEAPP:
        m_InputManager->SetActive(wParam != FALSE && !m_ConfirmingClose);
        m_ResetFrameClock = true;
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_SIZE || (wParam & 0xfff0) == SC_MAXIMIZE)
            return 0;
        break;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED && FAILED(m_Game->Resize(LOWORD(lParam), HIWORD(lParam))))
            ReportFailure(L"DX11 の画面サイズ更新に失敗しました。");
        return 0;
    case WM_DPICHANGED:
        UpdateWindowForDpi(*reinterpret_cast<const RECT*>(lParam));
        return 0;
    case WM_EXITSIZEMOVE:
        m_ResetFrameClock = true;
        break;
    case WM_INPUTLANGCHANGE:
        ImmAssociateContextEx(m_Window, nullptr, 0);
        return 0;
    case WM_IME_SETCONTEXT:
    case WM_IME_STARTCOMPOSITION:
    case WM_IME_COMPOSITION:
    case WM_IME_ENDCOMPOSITION:
    case WM_IME_CHAR:
        return 0;
    case WM_CLOSE:
        if (!m_ConfirmingClose)
        {
            m_ConfirmingClose = true;
            m_InputManager->SetActive(false);
            const int result = MessageBoxW(m_Window, L"ゲームを終了しますか？", kWindowTitle,
                MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
            m_ConfirmingClose = false;
            m_InputManager->SetActive(GetForegroundWindow() == m_Window);
            m_ResetFrameClock = true;
            if (result == IDYES)
                PostQuitMessage(EXIT_SUCCESS);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(EXIT_SUCCESS);
        return 0;
    }
    if (m_DebugManager->ProcessMessage(m_Window, message, wParam, lParam))
        return 1;
    return DefWindowProcW(m_Window, message, wParam, lParam);
}

LRESULT CALLBACK Application::WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* app = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        app = static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        app->m_Window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    return app ? app->HandleMessage(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}
