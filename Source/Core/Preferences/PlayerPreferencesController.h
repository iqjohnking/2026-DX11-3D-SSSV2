#pragma once

#include <Windows.h>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "Core/Preferences/PlayerPreferences.h"

// プレイヤー設定の正本と、ウィンドウの切替を待つ画面設定を持つ。
// 一時停止メニューと開発用画面は変更を要求するだけで、採否と保存はこのクラスが決める。
// 画面以外の値の適用は Game、ウィンドウの切替は Application が行い、結果をここへ返す。
class PlayerPreferencesController final
{
public:
    struct Callbacks
    {
        // 画面以外の値を各システムへ適用する。false なら何も変えていないので、採用しない。
        std::function<bool(const PlayerPreferencesData&)> Apply;
        // 一時停止メニューへ知らせる文。空文字は表示を消す。
        std::function<void(const std::string&)> ShowMessage;
    };

    // 保存済みの設定を読み、適用する。壊れていれば元ファイルを残し、中性値で続ける。
    // Game が自分を捕捉した関数を渡す。このクラスは Game のメンバーなので、捕捉先より長く生きない。
    void Initialize(HWND window, std::span<const PreferenceOption> options, Callbacks callbacks);
    const PlayerPreferencesData& GetCurrent() const { return m_Current; }
    // 今のモニターに収まる最大の解像度の番号。
    int GetMaxResolution() const;

    // 画面以外の変更を適用できたときだけ採用する。保存は SaveIfDirty でまとめて行う。
    bool Change(const PlayerPreferencesData& preferences);

    // 画面の変更は Application がウィンドウを切り替えるまで待たせる。解像度はモニターに収まる値へ丸める。
    void RequestDisplaySettings(const PlayerPreferencesData& preferences);
    bool HasPendingDisplaySettings() const { return m_HasPendingDisplaySettings; }
    const PlayerPreferencesData& GetPendingDisplaySettings() const { return m_PendingDisplaySettings; }
    // Application がウィンドウを切り替えた結果を受け取り、待っていた設定全体を採用して保存する。
    bool CompleteDisplaySettings(bool isApplied);
    // 拒否した表示設定を元に戻せなかった時、実際の画面状態を偏好へ記録して知らせる。
    void RecordDisplayRestoreFailure(int windowMode, int resolution);
    const std::string& GetDisplaySettingsMessage() const { return m_DisplaySettingsMessage; }
#if defined(_DEBUG)
    void SetFrameLimit(int limit);
#endif

    // メニューを閉じたときなど、変更済みの設定をまとめて保存する。失敗時は次の機会に再度試す。
    void SaveIfDirty();

private:
    void ReportDisplayFailure(const char* message);

    HWND m_Window = nullptr;
    // 一時停止メニューの定義から写した、保存時の検証に使う項目の範囲。
    std::vector<PreferenceOption> m_Options;
    Callbacks m_Callbacks;
    PlayerPreferencesData m_Current;
    PlayerPreferencesData m_PendingDisplaySettings;
    bool m_HasPendingDisplaySettings = false;
    std::string m_DisplaySettingsMessage;
    bool m_IsDirty = false;
};
