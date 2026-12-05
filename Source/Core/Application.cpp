#include "Core/Application.h"

#include <chrono>
#include <cstdlib>
#include <cwchar>
#include <memory>
#include <ratio>
#include <string>
#include <thread>

#include <imm.h>

#if defined(_DEBUG)
#include "Tools/Debug/DebugManager.h"
#endif
#include "Core/Game.h"

#include "Input/InputManager.h"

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
// 診断に不正な UTF-8 が混ざっていても、残りの文字は表示する。
std::wstring BuildErrorMessage(std::wstring message, const std::string& error)
{
    if (error.empty())
    {
        return message;
    }

    const int length = MultiByteToWideChar(CP_UTF8, 0, error.c_str(), -1, nullptr, 0);
    if (length > 0)
    {
        std::wstring details(static_cast<std::size_t>(length), L'\0');
        if (MultiByteToWideChar(CP_UTF8, 0, error.c_str(), -1, details.data(), length) > 0)
        {
            details.pop_back();
            message += L"\n\n";
            message += details;
        }
    }
    return message;
}

void WaitForFrameLimit(HANDLE timer, std::chrono::steady_clock::time_point frameStart, int frameLimit)
{
    if (frameLimit == 2)
    {
        return;
    }

    const int fps = (frameLimit == 0) ? 30 : 60;
    const std::chrono::duration<double> frameDuration(1.0 / static_cast<double>(fps));
    const std::chrono::steady_clock::time_point deadline =
        frameStart + std::chrono::duration_cast<std::chrono::steady_clock::duration>(frameDuration);
    const std::chrono::steady_clock::duration remaining = deadline - std::chrono::steady_clock::now();
    if (remaining <= std::chrono::steady_clock::duration::zero())
    {
        return;
    }

    // Windows の相対時刻は負の 100 ナノ秒単位。描画で使った時間は待たない。
    using TimerDuration = std::chrono::duration<LONGLONG, std::ratio<1, 10'000'000>>;
    LARGE_INTEGER dueTime{};
    dueTime.QuadPart = -std::chrono::ceil<TimerDuration>(remaining).count();
    if (timer && SetWaitableTimer(timer, &dueTime, 0, nullptr, nullptr, FALSE) &&
        WaitForSingleObject(timer, INFINITE) == WAIT_OBJECT_0)
    {
        return;
    }

    // 高精度タイマーが使えない場合も、従来の待機で上限を維持する。
    std::this_thread::sleep_until(deadline);
}

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr DWORD kWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
}

// ===== 準備 =====

int Application::Run(HINSTANCE instance, int showCommand)
{
    m_Game = Game::GetInstance();
    m_InputManager = InputManager::GetInstance();
#if defined(_DEBUG)
    m_DebugManager = DebugManager::GetInstance();
#endif
    m_Window = CreateAppWindow(instance);
    if (!m_Window)
    {
        MessageBoxW(nullptr, L"ウィンドウの作成に失敗しました。", kWindowTitle, MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    // このゲームでは文字を入力しないため、ウィンドウの IME を無効にする。
    ImmAssociateContextEx(m_Window, nullptr, 0);
    RECT client{};
    std::string startupError;
    HRESULT initializeResult = E_FAIL;
    if (GetClientRect(m_Window, &client))
    {
        initializeResult = m_Game->Initialize(m_Window, static_cast<UINT>(client.right - client.left),
            static_cast<UINT>(client.bottom - client.top), startupError);
    }
    else
    {
        const DWORD windowError = GetLastError();
        if (windowError != ERROR_SUCCESS)
        {
            initializeResult = HRESULT_FROM_WIN32(windowError);
        }
        startupError = "ウィンドウの表示領域を取得できませんでした。";
    }
    if (FAILED(initializeResult))
    {
        std::wstring message = BuildErrorMessage(L"ゲームの初期化に失敗しました。", startupError);
        wchar_t code[32]{};
        swprintf_s(code, L"\nHRESULT: 0x%08lX", static_cast<unsigned long>(initializeResult));
        message += code;
        OutputDebugStringW(message.c_str());
        m_IsModalDialogOpen = true;
        MessageBoxW(m_Window, message.c_str(), kWindowTitle, MB_OK | MB_ICONERROR);
        m_IsModalDialogOpen = false;
        m_Game->Shutdown();
        DestroyWindow(m_Window);
        UnregisterClassW(kWindowClass, instance);
        return EXIT_FAILURE;
    }

    PlayerPreferencesController& preferences = m_Game->GetPreferences();
    preferences.RequestDisplaySettings(preferences.GetCurrent());
    // 起動時に最大化を指定されても、固定サイズの通常ウィンドウで表示する。
    ShowWindow(m_Window, (showCommand == SW_SHOWMINIMIZED) ? SW_SHOWMINIMIZED : SW_SHOWNORMAL);
    const int exitCode = MainLoop();
    UpdateMouseCapture(false);
    m_Game->Shutdown();
    if (IsWindow(m_Window))
    {
        DestroyWindow(m_Window);
    }
    UnregisterClassW(kWindowClass, instance);
    m_Window = nullptr;
    return exitCode;
}

HWND Application::CreateAppWindow(HINSTANCE instance)
{
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
    {
        SetProcessDPIAware();
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass))
    {
        return nullptr;
    }

    RECT rectangle{ 0, 0, kWindowWidth, kWindowHeight };
    if (!AdjustWindowRectExForDpi(&rectangle, kWindowStyle, FALSE, 0, GetDpiForSystem()))
    {
        UnregisterClassW(kWindowClass, instance);
        return nullptr;
    }
    HWND window = CreateWindowExW(
        0,
        kWindowClass,
        kWindowTitle,
        kWindowStyle,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rectangle.right - rectangle.left,
        rectangle.bottom - rectangle.top,
        nullptr,
        nullptr,
        instance,
        this);
    if (!window)
    {
        UnregisterClassW(kWindowClass, instance);
    }
    return window;
}

// ===== 毎フレーム =====

int Application::MainLoop()
{
    const std::unique_ptr<void, decltype(&CloseHandle)> frameTimer(
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
            TIMER_MODIFY_STATE | SYNCHRONIZE),
        CloseHandle);
    if (!frameTimer)
    {
        OutputDebugStringW(L"高精度のフレームタイマーを作成できませんでした。\n");
    }

    PlayerPreferencesController& preferences = m_Game->GetPreferences();
    MSG message{};
    std::chrono::steady_clock::time_point previousTime = std::chrono::steady_clock::now();
    while (message.message != WM_QUIT && !m_IsFailed)
    {
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        else if (IsIconic(m_Window))
        {
            WaitMessage();
            m_IsFrameClockResetRequested = true;
        }
        else
        {
            if (!preferences.HasPendingDisplaySettings() && preferences.GetCurrent().Resolution > preferences.GetMaxResolution())
            {
                preferences.RequestDisplaySettings(preferences.GetCurrent());
            }
            if (preferences.HasPendingDisplaySettings())
            {
                PlayerPreferencesData requested = preferences.GetPendingDisplaySettings();
                preferences.RequestDisplaySettings(requested);
                requested = preferences.GetPendingDisplaySettings();
                PlayerPreferencesData previous = preferences.GetCurrent();
                previous.WindowMode = m_IsFullscreen ? 1 : 0;
                previous.Resolution = m_AppliedResolution;
                const bool isApplied = ApplyDisplaySettings(requested);
                if (preferences.CompleteDisplaySettings(isApplied))
                {
                    m_AppliedResolution = requested.Resolution;
                    m_HasAppliedDisplaySettings = true;
                }
                else
                {
                    if (isApplied)
                    {
                        // 画面はすでに requested。戻しが途中で失敗した時の内部復元先もこちらにする。
                        m_AppliedResolution = requested.Resolution;
                        if (ApplyDisplaySettings(previous))
                        {
                            m_AppliedResolution = previous.Resolution;
                        }
                        else
                        {
                            preferences.RecordDisplayRestoreFailure(m_IsFullscreen ? 1 : 0, m_AppliedResolution);
                        }
                    }
                    if (!m_HasAppliedDisplaySettings && SUCCEEDED(m_DisplayRestoreError) && SUCCEEDED(m_OutputResizeError))
                    {
                        if (m_HasTriedDisplayFallback)
                        {
                            ReportFailure(L"画面設定の初期化に失敗しました。");
                            return EXIT_FAILURE;
                        }
                        m_HasTriedDisplayFallback = true;
                        preferences.RequestDisplaySettings(previous);
                    }
                }
                m_IsFrameClockResetRequested = true;
            }
            if (FAILED(m_DisplayRestoreError) || FAILED(m_OutputResizeError))
            {
                const HRESULT restoreError = FAILED(m_DisplayRestoreError) ? m_DisplayRestoreError : m_OutputResizeError;
                ReportFailure(L"DX11 の画面設定を復元できませんでした。", restoreError);
                return EXIT_FAILURE;
            }
            const std::chrono::steady_clock::time_point currentTime = std::chrono::steady_clock::now();
            if (m_IsFrameClockResetRequested)
            {
                previousTime = currentTime;
                m_IsFrameClockResetRequested = false;
            }
            const float deltaTime = std::chrono::duration<float>(currentTime - previousTime).count();
            previousTime = currentTime;
            std::string sceneLoadError;
            m_Game->Update(deltaTime, sceneLoadError);
            if (m_Game->ConsumeExitRequest())
            {
                PostMessageW(m_Window, WM_CLOSE, 0, 0);
            }
            UpdateMouseCapture(m_Game->IsMouseLookActive() && m_InputManager->IsActive() && !m_IsModalDialogOpen);
            if (m_IsFailed)
            {
                return EXIT_FAILURE;
            }
            // フレーム上限は描画後に待ち、無制限では待たない。
            const HRESULT drawResult = m_Game->Draw();
            if (FAILED(drawResult))
            {
                ReportFailure(L"DX11 の描画に失敗しました。", drawResult, sceneLoadError);
                return EXIT_FAILURE;
            }
            WaitForFrameLimit(frameTimer.get(), currentTime, preferences.GetCurrent().FrameLimit);
            if (!sceneLoadError.empty())
            {
                const std::wstring errorMessage = BuildErrorMessage(L"シーンの読み込みに失敗しました。", sceneLoadError);
                UpdateMouseCapture(false);
                m_IsModalDialogOpen = true;
                m_InputManager->SetActive(false);
                MessageBoxW(m_Window, errorMessage.c_str(), L"読み込みエラー", MB_OK | MB_ICONERROR);
                m_IsModalDialogOpen = false;
                m_InputManager->SetActive(GetForegroundWindow() == m_Window);
                m_IsFrameClockResetRequested = true;
            }
        }
    }
    if (m_IsFailed)
    {
        return EXIT_FAILURE;
    }
    return static_cast<int>(message.wParam);
}

LRESULT Application::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_SETCURSOR:
        if (m_IsMouseCaptured && LOWORD(lParam) == HTCLIENT)
        {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
        if (wParam == VK_F11)
        {
            // 押しっぱなしによるキーリピートでは切り替えない。
            if (!m_IsFailed && (lParam & (1LL << 30)) == 0 && !ToggleFullscreen())
            {
                ReportFailure(L"画面モードの切り替えに失敗しました。");
            }
            return 0;
        }
        break;
    case WM_ACTIVATE:
        // V1 と同じく、全画面でフォーカスを失った場合は最小化する。
        if (LOWORD(wParam) == WA_INACTIVE && m_IsFullscreen && !m_IsModalDialogOpen && !m_IsFailed)
        {
            ShowWindow(m_Window, SW_MINIMIZE);
        }
        break;
    case WM_ACTIVATEAPP:
        if (!wParam)
        {
            UpdateMouseCapture(false);
        }
        m_InputManager->SetActive(wParam != FALSE && !m_IsModalDialogOpen);
        m_IsFrameClockResetRequested = true;
        break;
    case WM_SYSCOMMAND:
        // Alt によるメニューモードへの移行を防ぎ、ゲームの更新を継続する。
        if ((wParam & 0xfff0) == SC_KEYMENU)
        {
            return 0;
        }
        if ((wParam & 0xfff0) == SC_SIZE || (wParam & 0xfff0) == SC_MAXIMIZE)
        {
            return 0;
        }
        break;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED && !m_IsFailed)
        {
            // V1 と同じく、Windows のサイズ通知に合わせて描画先も更新する。
            const HRESULT result = m_Game->Resize(LOWORD(lParam), HIWORD(lParam));
            if (m_Game->HasOutputTarget())
            {
                m_OutputResizeError = S_OK;
            }
            else if (FAILED(result))
            {
                m_OutputResizeError = result;
            }
            if (FAILED(result))
            {
                m_IsResizeFailed = true;
                OutputDebugStringW(L"DX11 の画面サイズ更新に失敗しました。\n");
            }
            m_IsFrameClockResetRequested = true;
        }
        return 0;
    case WM_DPICHANGED:
        UpdateWindowForDpi(*reinterpret_cast<const RECT*>(lParam));
        return 0;
    case WM_EXITSIZEMOVE:
        m_IsFrameClockResetRequested = true;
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
        if (!m_IsModalDialogOpen)
        {
            UpdateMouseCapture(false);
            m_IsModalDialogOpen = true;
            m_InputManager->SetActive(false);
            const int result = MessageBoxW(
                m_Window,
                L"ゲームを終了しますか？",
                kWindowTitle,
                MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
            m_IsModalDialogOpen = false;
            m_InputManager->SetActive(GetForegroundWindow() == m_Window);
            m_IsFrameClockResetRequested = true;
            if (result == IDYES)
            {
                PostQuitMessage(EXIT_SUCCESS);
            }
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(EXIT_SUCCESS);
        return 0;
    }
    // Debug ビルドでは Windows の入力メッセージを ImGui にも渡す。
#if defined(_DEBUG)
    if (m_DebugManager->ProcessMessage(m_Window, message, wParam, lParam))
    {
        return 1;
    }
#endif
    return DefWindowProcW(m_Window, message, wParam, lParam);
}

LRESULT CALLBACK Application::WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    Application* app = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        const CREATESTRUCTW* creation = reinterpret_cast<CREATESTRUCTW*>(lParam);
        if (!creation) return FALSE;

        app = static_cast<Application*>(creation->lpCreateParams);
        if (!app) return FALSE;

        app->m_Window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (app)
    {
        return app->HandleMessage(message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// ===== 細部 =====

bool Application::ToggleFullscreen()
{
    PlayerPreferencesController& preferences = m_Game->GetPreferences();
    PlayerPreferencesData requested = preferences.GetCurrent();
    if (preferences.HasPendingDisplaySettings())
    {
        requested = preferences.GetPendingDisplaySettings();
    }
    requested.WindowMode = (requested.WindowMode == 0) ? 1 : 0;
    requested.Resolution = preferences.GetMaxResolution();
    if (requested.WindowMode == 0 && requested.Resolution > 0)
    {
        --requested.Resolution;
    }
    preferences.RequestDisplaySettings(requested);
    return true;
}

bool Application::ApplyDisplaySettings(const PlayerPreferencesData& preferences)
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const HMONITOR monitor = MonitorFromWindow(m_Window, MONITOR_DEFAULTTONEAREST);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return false;
    RECT previousBounds{};
    if (!GetWindowRect(m_Window, &previousBounds)) return false;
    const int previousResolution = m_AppliedResolution;
    const bool wasFullscreen = m_IsFullscreen;
    if (FAILED(m_Game->SetRenderSize(preferences.Resolution))) return false;

    const auto restoreRenderSize = [this, previousResolution]()
    {
        const HRESULT result = m_Game->SetRenderSize(previousResolution);
        if (FAILED(result))
        {
            m_DisplayRestoreError = result;
        }
    };
    const bool isFullscreen = preferences.WindowMode == 1;
    const DWORD style = isFullscreen ? WS_POPUP | WS_MINIMIZEBOX : kWindowStyle;
    RECT bounds = info.rcMonitor;
    if (!isFullscreen)
    {
        RECT rectangle{0, 0, PlayerPreferences::kResolutionWidths[preferences.Resolution],
            PlayerPreferences::kResolutionHeights[preferences.Resolution]};
        if (!AdjustWindowRectExForDpi(&rectangle, style, FALSE, 0, GetDpiForWindow(m_Window)))
        {
            restoreRenderSize();
            return false;
        }
        const int width = rectangle.right - rectangle.left;
        const int height = rectangle.bottom - rectangle.top;
        const int monitorWidth = bounds.right - bounds.left;
        const int monitorHeight = bounds.bottom - bounds.top;
        if (width <= monitorWidth && height <= monitorHeight)
        {
            bounds.left += (monitorWidth - width) / 2;
            bounds.top += (monitorHeight - height) / 2;
        }
        bounds.right = bounds.left + width;
        bounds.bottom = bounds.top + height;
    }
    SetLastError(0);
    const LONG_PTR previousStyle = SetWindowLongPtrW(m_Window, GWL_STYLE, style);
    if (!previousStyle && GetLastError())
    {
        restoreRenderSize();
        return false;
    }
    m_IsFullscreen = isFullscreen;
    m_IsResizeFailed = false;
    const bool isPositioned = SetWindowPos(m_Window, HWND_TOP, bounds.left, bounds.top, bounds.right - bounds.left,
        bounds.bottom - bounds.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW) != FALSE;
    if (!isPositioned || m_IsResizeFailed)
    {
        m_IsFullscreen = wasFullscreen;
        SetLastError(0);
        const LONG_PTR restoredStyle = SetWindowLongPtrW(m_Window, GWL_STYLE, previousStyle);
        const DWORD styleError = restoredStyle ? ERROR_SUCCESS : GetLastError();
        const BOOL isWindowRestored = SetWindowPos(m_Window, HWND_TOP, previousBounds.left, previousBounds.top,
            previousBounds.right - previousBounds.left, previousBounds.bottom - previousBounds.top,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        const DWORD windowError = isWindowRestored ? ERROR_SUCCESS : GetLastError();
        restoreRenderSize();
        if (styleError != ERROR_SUCCESS || !isWindowRestored)
        {
            const DWORD error = (styleError != ERROR_SUCCESS) ? styleError : windowError;
            m_DisplayRestoreError = (error != ERROR_SUCCESS) ? HRESULT_FROM_WIN32(error) : E_FAIL;
        }
        return false;
    }
    return !m_IsFailed;
}

void Application::UpdateWindowForDpi(const RECT& suggested)
{
    RECT bounds = suggested;
    if (m_IsFullscreen)
    {
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        const HMONITOR monitor = MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST);
        if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo))
        {
            ReportFailure(L"画面の情報を取得できませんでした。");
            return;
        }
        bounds = monitorInfo.rcMonitor;
    }
    else
    {
        const int resolution = m_Game->GetPreferences().GetCurrent().Resolution;
        RECT rectangle{0, 0, PlayerPreferences::kResolutionWidths[resolution], PlayerPreferences::kResolutionHeights[resolution]};
        if (!AdjustWindowRectExForDpi(&rectangle, kWindowStyle, FALSE, 0, GetDpiForWindow(m_Window)))
        {
            ReportFailure(L"DPI の更新に失敗しました。");
            return;
        }
        bounds.right = bounds.left + rectangle.right - rectangle.left;
        bounds.bottom = bounds.top + rectangle.bottom - rectangle.top;
    }
    if (!SetWindowPos(m_Window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
        bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE))
    {
        ReportFailure(L"ウィンドウサイズの更新に失敗しました。");
    }
    m_IsFrameClockResetRequested = true;
}

void Application::UpdateMouseCapture(bool isEnabled)
{
    isEnabled = isEnabled && GetForegroundWindow() == m_Window && !IsIconic(m_Window);
    if (isEnabled)
    {
        RECT client{};
        if (!GetClientRect(m_Window, &client)) return;

        POINT corners[2]{{client.left, client.top}, {client.right, client.bottom}};
        if (!ClientToScreen(m_Window, &corners[0]) || !ClientToScreen(m_Window, &corners[1])) return;

        const RECT screen{corners[0].x, corners[0].y, corners[1].x, corners[1].y};
        if (!ClipCursor(&screen)) return;

        SetCursor(nullptr);
        m_IsMouseCaptured = true;
    }
    else if (m_IsMouseCaptured)
    {
        ClipCursor(nullptr);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        m_IsMouseCaptured = false;
    }
}

void Application::ReportFailure(const wchar_t* text, HRESULT error, const std::string& detail)
{
    // ダイアログ中の再通知で同じエラーを重ねず、失敗後は描画を停止する。
    if (m_IsFailed)
    {
        return;
    }
    m_IsFailed = true;
    std::wstring message = BuildErrorMessage(text, detail);
    wchar_t code[32]{};
    swprintf_s(code, L"\nHRESULT: 0x%08lX", static_cast<unsigned long>(error));
    message += code;
    OutputDebugStringW(message.c_str());
    MessageBoxW(m_Window, message.c_str(), kWindowTitle, MB_OK | MB_ICONERROR);
    PostQuitMessage(EXIT_FAILURE);
}
