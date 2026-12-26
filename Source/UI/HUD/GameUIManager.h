#pragma once

#include <span>
#include <string>
#include <optional>
#include <string_view>
#include "UI/HUD/ActionHintsUI.h"
#include "UI/HUD/BannerUI.h"
#include "UI/HUD/CutsceneSkipUI.h"
#include "UI/HUD/DroneCooldownUI.h"
#include "UI/HUD/LockOnUI.h"
#include "UI/HUD/MinimapUI.h"
#include "UI/HUD/HealthUI.h"
#include "UI/HUD/CounterWarningUI.h"
#include "UI/HUD/VictoryUI.h"
#include "UI/HUD/GameOverUI.h"

class Renderer;
class GamepadIcons;
class Camera;
struct UiTextData;

/// Draw の間だけ有効な表示値。ActionHints は呼び出し側の配列を借用する。
struct GameUIState
{
    // 体力などの遊び用の表示を出さない。演出の字卡・スキップの案内・勝敗の画面は出す。
    bool IsHudHidden = false;
    bool IsVictoryVisible = false;
    bool IsVictoryConfirmVisible = false;
    bool IsJustEvadeMessageVisible = false;
    bool IsGameOverVisible = false;
    bool IsGameOverRetrySelected = true;
    int Health = 0;
    int MaxHealth = 0;
    // ロック中の対象と、未ロック時に押せば選ばれる候補。同時には値を持たない。
    std::optional<DirectX::SimpleMath::Vector3> LockOnPosition;
    std::uint64_t LockOnTargetId = 0;
    std::optional<DirectX::SimpleMath::Vector3> LockOnCandidatePosition;
    // 攻撃の命中直前の予告。Progress は 0 で開始、1 で命中。
    std::optional<DirectX::SimpleMath::Vector3> CounterWarningPosition;
    float CounterWarningProgress = 0.0f;
    CounterWarningType CounterWarningKind = CounterWarningType::JustEvade;
    // 特殊射撃の再使用待ち。待っていなければ位置を持たない。
    std::optional<DirectX::SimpleMath::Vector3> DroneCooldownPosition;
    float DroneCooldownRemainingSeconds = 0.0f;
    float DroneCooldownRemainingRatio = 0.0f;
    // 小地図。出さない間は値を持たない。
    std::optional<MinimapUIState> Minimap;
    // 演出を飛ばす提示。暗転が 0 より大きい間は HUD と文字を隠して黒だけ描く。
    std::optional<float> SkipPromptElapsed;
    bool IsSkipAllowed = false;
    float SkipHoldProgress = 0.0f;
    std::optional<float> SkipDeniedElapsed;
    float SkipFadeAlpha = 0.0f;
    // 演出が出している字卡。空なら無し。
    std::string_view BannerName;
    float BannerElapsed = 0.0f;
#if defined(_DEBUG)
    std::optional<float> LockOnPreviewProgress;
#endif
    std::span<const ActionHint> ActionHints;
};

/// GameScene が所有する HUD。表示用の値だけを受け取り、キャラクターは保持しない。
class GameUIManager final
{
public:
    bool Initialize(const UiTextData& texts, std::string& error);
#if defined(_DEBUG)
    bool ApplyEditorSettings(const GameUISettings& settings, const UiTextData& texts, std::string& error);
#endif
    /// 小地図の中央から枠までに映る実際の距離（メートル）。
    float GetMinimapWorldRadius() const { return m_MinimapUI.GetWorldRadius(); }
    void Update(float deltaTime, std::uint64_t lockOnTargetId);
    void Draw(Renderer& renderer, const Camera& camera, GamepadIcons& icons, const UiTextData& texts, const GameUIState& state);

private:
    void ApplySettings(const GameUISettings& settings, const UiTextData& texts);
    ActionHintsUI m_ActionHintsUI;
    CounterWarningUI m_CounterWarningUI;
    LockOnUI m_LockOnUI;
    HealthUI m_HealthUI;
    VictoryUI m_VictoryUI;
    GameOverUI m_GameOverUI;
    CutsceneSkipUI m_CutsceneSkipUI;
    DroneCooldownUI m_DroneCooldownUI;
    MinimapUI m_MinimapUI;
    BannerUI m_BannerUI;
    JustEvadeUISettings m_JustEvadeSettings;
    DirectX::SimpleMath::Vector2 m_ReferenceSize{0.0f, 0.0f};
    bool m_IsActionHintsFailureReported = false;
    bool m_IsHealthFailureReported = false;
};
