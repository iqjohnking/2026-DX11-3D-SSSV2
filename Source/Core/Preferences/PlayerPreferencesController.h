#pragma once

#include <Windows.h>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "Core/Preferences/PlayerPreferences.h"
#include "UI/UiTextData.h"

/// プレイヤー設定の正本と、ウィンドウの切替を待つ画面設定を持つ。
/// 一時停止メニューと開発用画面は変更を要求するだけで、採否と保存はこのクラスが決める。
/// 画面以外の値の適用は Game、ウィンドウの切替は Application が行い、結果をここへ返す。
class PlayerPreferencesController final
{
public:
    struct Callbacks
    {
        /// 画面以外の値を各システムへ適用する。false なら何も変えていないので、採用しない。
        std::function<bool(const PlayerPreferencesData&)> Apply;
        /// 一時停止メニューへ知らせる文。値がなければ表示を消す。
        std::function<void(std::optional<UiTextId>)> ShowMessage;
    };

    /// 保存済みの設定を読み、適用する。読み込みに失敗したらファイルと現在値を保つ。適用に失敗したら初期値を試す。
    /// Game が自分を捕捉した関数を渡す。このクラスは Game のメンバーなので、捕捉先より長く生きない。
    void Initialize(HWND window, std::span<const PreferenceOption> options, Callbacks callbacks);
    const PlayerPreferencesData& GetCurrent() const { return m_Current; }
    /// 今のモニターに収まる最大の解像度の番号。
    int GetMaxResolution() const;

    /// 画面以外の変更を適用できたときだけ採用する。保存は SaveIfDirty でまとめて行う。
    bool Change(const PlayerPreferencesData& preferences);

    /// 画面の変更は Application がウィンドウを切り替えるまで待たせる。解像度はモニターに収まる値へ丸める。
    void RequestDisplaySettings(const PlayerPreferencesData& preferences);
    bool HasPendingDisplaySettings() const { return m_HasPendingDisplaySettings; }
    /// HasPendingDisplaySettings() が true の間に、Application が適用候補を読む。
    const PlayerPreferencesData& GetPendingDisplaySettings() const { return m_PendingDisplaySettings; }
    /// 表示と他の設定の適用に成功したら、待機中の設定を採用して保存を試みる。
    /// 適用できなければ false。保存だけ失敗した場合は true を返し、次の機会に保存を試みる。
    bool CompleteDisplaySettings(bool isApplied);
    /// 表示設定を元に戻せなかった場合に、実際の表示モードと解像度を記録し、復元に失敗したことを知らせる。
    void RecordDisplayRestoreFailure(int windowMode, int resolution);
    std::optional<UiTextId> GetDisplaySettingsMessage() const { return m_DisplaySettingsMessage; }
#if defined(_DEBUG)
    std::span<const PreferenceOption> GetOptions() const { return m_Options; }
    bool HasUnsavedChanges() const { return m_IsDirty; }
#endif

    /// メニューを閉じたときなど、変更済みの設定をまとめて保存する。失敗時は次の機会に再度試す。
    void SaveIfDirty();

private:
    void ReportDisplayFailure(UiTextId message);

    HWND m_Window = nullptr;
    // 一時停止メニューの定義から写した、保存時の検証に使う項目の範囲。
    std::vector<PreferenceOption> m_Options;
    Callbacks m_Callbacks;
    PlayerPreferencesData m_Current;
    PlayerPreferencesData m_PendingDisplaySettings;
    bool m_HasPendingDisplaySettings = false;
    std::optional<UiTextId> m_DisplaySettingsMessage;
    bool m_IsDirty = false;
};
