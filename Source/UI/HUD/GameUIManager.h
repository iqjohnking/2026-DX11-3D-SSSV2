#pragma once

#include <span>
#include <string>
#include <optional>
#include "UI/HUD/ActionHintsUI.h"
#include "UI/HUD/LockOnUI.h"
#include "UI/HUD/HealthUI.h"

class Renderer;
class InputActions;
class Camera;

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
    std::span<const ActionHint> ActionHints;
};

// GameScene が所有する HUD。表示用の値だけを受け取り、キャラクターは保持しない。
class GameUIManager final
{
public:
    bool Initialize(const struct UiTextData& texts, std::string& error);
    void Update(float deltaTime, std::uint64_t lockOnTargetId);
    void Draw(Renderer& renderer, const Camera& camera, const InputActions& input, const GameUIState& state);

private:
    ActionHintsUI m_ActionHintsUI;
    LockOnUI m_LockOnUI;
    HealthUI m_HealthUI;
    VictoryUISettings m_VictorySettings;
    GameOverUISettings m_GameOverSettings;
    JustEvadeUISettings m_JustEvadeSettings;
    DirectX::SimpleMath::Vector2 m_ReferenceSize{0.0f, 0.0f};
    bool m_IsActionHintsFailureReported = false;
    bool m_IsHealthFailureReported = false;
};
