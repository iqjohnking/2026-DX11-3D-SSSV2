#pragma once

#include <span>
#include <string>
#include <optional>
#include "UI/HUD/ActionHintsUI.h"
#include "UI/HUD/LockOnUI.h"
#include "UI/HUD/HealthUI.h"
#include "UI/HUD/MeleeWarningUI.h"
#include "UI/HUD/VictoryUI.h"
#include "UI/HUD/GameOverUI.h"

class Renderer;
class GamepadIcons;
class Camera;
struct UiTextData;

// Draw の間だけ有効な表示値。ActionHints は呼び出し側の配列を借用する。
struct GameUIState
{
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
    // 近接攻撃の命中直前の予告。Progress は 0 で開始、1 で命中。
    std::optional<DirectX::SimpleMath::Vector3> MeleeWarningPosition;
    float MeleeWarningProgress = 0.0f;
#if defined(_DEBUG)
    std::optional<float> LockOnPreviewProgress;
#endif
    std::span<const ActionHint> ActionHints;
};

// GameScene が所有する HUD。表示用の値だけを受け取り、キャラクターは保持しない。
class GameUIManager final
{
public:
    bool Initialize(const UiTextData& texts, std::string& error);
#if defined(_DEBUG)
    bool ApplyEditorSettings(const GameUISettings& settings, const UiTextData& texts, std::string& error);
#endif
    void Update(float deltaTime, std::uint64_t lockOnTargetId);
    void Draw(Renderer& renderer, const Camera& camera, GamepadIcons& icons, const UiTextData& texts, const GameUIState& state);

private:
    void ApplySettings(const GameUISettings& settings, const UiTextData& texts);
    ActionHintsUI m_ActionHintsUI;
    MeleeWarningUI m_MeleeWarningUI;
    LockOnUI m_LockOnUI;
    HealthUI m_HealthUI;
    VictoryUI m_VictoryUI;
    GameOverUI m_GameOverUI;
    JustEvadeUISettings m_JustEvadeSettings;
    DirectX::SimpleMath::Vector2 m_ReferenceSize{0.0f, 0.0f};
    bool m_IsActionHintsFailureReported = false;
    bool m_IsHealthFailureReported = false;
};
