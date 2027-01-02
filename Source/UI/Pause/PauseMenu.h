#pragma once

#include <optional>
#include <string>
#include <vector>
#include "UI/Pause/PauseMenuDefinition.h"
#include "UI/Pause/PauseMenuView.h"
#include "UI/UiTextData.h"

class InputActions;
class Renderer;
class GamepadIcons;

/// Game が所有するポーズメニュー。入力を受けて画面を切り替え、メニューの選択と表示状態を管理する。
/// 設定の変更やフォトモードの開始は要求として返し、採否は Game が決める。
class PauseMenu final
{
public:
    using Screen = PauseMenuScreen;
    enum class Command { None, Resume, ReturnToTitle, BeginPhoto, EndPhoto, PreferencesChanged };
    PauseMenu();
    ~PauseMenu();
    bool Initialize(std::string& error);
    void Shutdown();
    void Open(int authoredShadowQuality);
    void Close();
    /// Game が撮影用カメラを開始できたときに呼ぶ。メインメニューからフォトモードの画面へ切り替える。
    void EnterPhotoMode();
    /// current は現在の設定。PreferencesChanged のとき、変更後の全体を outProposed へ返す。
    Command Update(const InputActions& input, const PlayerPreferencesData& current, PlayerPreferencesData& outProposed, int maxResolution,
        float realDeltaTime);
    void Draw(Renderer& renderer, const PlayerPreferencesData& preferences, const UiTextData& texts, GamepadIcons& icons, int maxResolution);
    bool IsOpen() const { return m_Screen != Screen::Closed; }
    bool IsPhotoMode() const { return m_Screen == Screen::PhotoMode; }
    bool IsHudVisible() const { return !IsPhotoMode() || m_IsHudVisible; }
    const PauseMenuDefinition& GetDefinition() const { return m_Definition; }
    /// メニューの下に出す知らせ。値がなければ消す。
    void SetMessage(std::optional<UiTextId> message) { m_Message = message; }

private:
    void UpdateControlsRibbon(float realDeltaTime);
    std::vector<const PreferenceOption*> GetPageOptions() const;
    Command UpdateControls(const InputActions& input, int vertical, int horizontal, bool isConfirm);
    // 割り当て変更の入力待ち。押された入力を割り当てる。
    Command UpdateCapture(const InputActions& input, const PlayerPreferencesData& current, PlayerPreferencesData& outProposed);
    // 選択中の行が、設定を変えられる操作なら true。未実装の操作と固定の行は選べるだけ。
    bool IsControlsRowEditable() const;
    PauseMenuDefinition m_Definition;
    PauseMenuView m_View;
    Screen m_Screen = Screen::Closed;
    PreferencePage m_Page = PreferencePage::Camera;
    int m_SelectedMain = 0;
    int m_SelectedOption = 0;
    int m_AuthoredShadowQuality = 0;
    // 操作ページの列。行は m_SelectedOption を使う。
    int m_SelectedColumn = 0;
    bool m_IsCapturing = false;
    PauseControlsNotice m_ControlsNotice;
    float m_ControlsRibbonProgress = 0.0f;
    bool m_IsConfirmYes = false;
    bool m_IsHudVisible = true;
    std::optional<UiTextId> m_Message;
};
