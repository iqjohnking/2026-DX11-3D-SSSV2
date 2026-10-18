#pragma once

#include "CharacterBase.h"

// プレイヤーが操作するキャラクターの抽象基底。
// 入力に対する行動と外見は、具体的なキャラクターが実装する。
class PlayableCharacterBase : public CharacterBase
{
public:
    void SetInputEnabled(bool enabled) { m_InputEnabled = enabled; }
    bool IsInputEnabled() const { return m_InputEnabled; }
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
