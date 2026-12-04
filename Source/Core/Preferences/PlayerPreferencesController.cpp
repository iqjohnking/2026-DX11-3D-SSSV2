#include "Core/Preferences/PlayerPreferencesController.h"

#include <algorithm>
#include <iterator>
#include <utility>

// ===== 準備 =====

void PlayerPreferencesController::Initialize(HWND window, std::span<const PreferenceOption> options, Callbacks callbacks)
{
    m_Window = window;
    m_Options.assign(options.begin(), options.end());
    m_Callbacks = std::move(callbacks);

    std::string error;
    if (!PlayerPreferences::Load(m_Current, m_Options, error))
    {
        OutputDebugStringA((error + "\n").c_str());
        m_Callbacks.ShowMessage("設定ファイルを読み込めませんでした。");
    }
    if (!m_Callbacks.Apply(m_Current))
    {
        m_Current = PlayerPreferencesData{};
        m_Callbacks.Apply(m_Current);
        m_Callbacks.ShowMessage("保存した表示設定を適用できなかったため、初期設定を使用します。");
    }
}

#if defined(_DEBUG)
void PlayerPreferencesController::SetFrameLimit(int limit)
{
    if (limit < 0 || limit > 2 || limit == m_Current.FrameLimit) return;
    m_Current.FrameLimit = limit;
    m_IsDirty = true;
    SaveIfDirty();
}
#endif

// ===== 細部 =====

int PlayerPreferencesController::GetMaxResolution() const
{
    const HMONITOR monitor = MonitorFromWindow(m_Window, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return 0;
    const int width = info.rcMonitor.right - info.rcMonitor.left;
    const int height = info.rcMonitor.bottom - info.rcMonitor.top;
    int maximum = 0;
    for (int index = 1; index < static_cast<int>(std::size(PlayerPreferences::kResolutionWidths)); ++index)
    {
        if (PlayerPreferences::kResolutionWidths[index] <= width && PlayerPreferences::kResolutionHeights[index] <= height)
        {
            maximum = index;
        }
    }
    return maximum;
}

bool PlayerPreferencesController::Change(const PlayerPreferencesData& preferences)
{
    if (!m_Callbacks.Apply(preferences)) return false;

    m_Current = preferences;
    m_IsDirty = true;
    return true;
}

void PlayerPreferencesController::RequestDisplaySettings(const PlayerPreferencesData& preferences)
{
    m_PendingDisplaySettings = preferences;
    m_PendingDisplaySettings.Resolution = std::min(preferences.Resolution, GetMaxResolution());
    m_HasPendingDisplaySettings = true;
}

bool PlayerPreferencesController::CompleteDisplaySettings(bool isApplied)
{
    m_HasPendingDisplaySettings = false;
    if (!isApplied || !m_Callbacks.Apply(m_PendingDisplaySettings))
    {
        ReportDisplayFailure("表示設定を適用できませんでした。");
        return false;
    }
    m_DisplaySettingsMessage.clear();
    m_Current = m_PendingDisplaySettings;
    m_IsDirty = true;
    m_Callbacks.ShowMessage(std::string());
    SaveIfDirty();
    return true;
}

void PlayerPreferencesController::RecordDisplayRestoreFailure(int windowMode, int resolution)
{
    // 他の選択値は Apply が変えていないので、画面の二項目だけ実際に合わせる。
    m_Current.WindowMode = windowMode;
    m_Current.Resolution = resolution;
    m_IsDirty = true;
    SaveIfDirty();
    ReportDisplayFailure("表示設定を元に戻せませんでした。");
}

void PlayerPreferencesController::SaveIfDirty()
{
    if (!m_IsDirty) return;

    std::string error;
    if (!PlayerPreferences::Save(m_Current, m_Options, error))
    {
        // 待ち状態を残し、次の ClearWorld / Shutdown で再度保存を試みる。
        OutputDebugStringA(("Player preferences were not saved: " + error + "\n").c_str());
        return;
    }
    m_IsDirty = false;
}

void PlayerPreferencesController::ReportDisplayFailure(const char* message)
{
    m_DisplaySettingsMessage = message;
    m_Callbacks.ShowMessage(m_DisplaySettingsMessage);
}
