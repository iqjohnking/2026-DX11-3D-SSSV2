#pragma once

#include <vector>
#include "CharacterBase.h"
#include "ActionHint.h"

// プレイヤーが操作するキャラクターの抽象基底。
// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
public:
    void SetInputEnabled(bool enabled) { m_InputEnabled = enabled; }
    bool IsInputEnabled() const { return m_InputEnabled; }
    // UI へは操作の値だけを渡し、具体キャラクターの型を公開しない。
    // 呼び出し側の配列を再利用して毎フレームの確保を避ける。outHints は毎回作り直す。
    virtual void GetActionHints(std::vector<ActionHint>& outHints) const { outHints.clear(); }
    DirectX::SimpleMath::Vector3 GetMoveDirection() const;
    DirectX::SimpleMath::Vector3 GetLocomotionMoveDirection(
        const DirectX::SimpleMath::Vector3& inputDirection) const;
    void ApplyAreaMovementSettings(const AreaMovementSettings& settings);

protected:
    explicit PlayableCharacterBase(int maxHealth) : CharacterBase(maxHealth, Faction::Ally) {}
    void UpdateAreaMovementInput(float deltaTime);
private:
    bool m_InputEnabled = true;
    DirectX::SimpleMath::Vector3 BuildMoveDirection() const;
    DirectX::SimpleMath::Vector3 m_LastMoveInput{};
    DirectX::SimpleMath::Vector3 m_LastMoveDirection{};
    DirectX::SimpleMath::Vector3 m_HeldMoveInput{};
    DirectX::SimpleMath::Vector3 m_HeldMoveDirection{};
    float m_DirectionHoldRemaining = 0.0f;
};
