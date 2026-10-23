#pragma once

#include <memory>
#include <optional>
#include "EnemyRobotStates.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobot;
class EnemyRobotActionController;

// 標的を見て次の行動を選び、行動層へ要求する。実行可否と動作の実行は行動層が判断する。
class EnemyRobotAIController final
{
public:
    using State = EnemyRobotActionState;
    EnemyRobotAIController(const EnemyRobot& character, EnemyRobotActionController& action, std::weak_ptr<CharacterBase> target);
    // 行動層の Update より先に毎フレーム呼ぶ。
    void Update();

private:
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    bool CanApproach(const DirectX::SimpleMath::Vector3& targetPosition, State moveState) const;
    const EnemyRobot& m_Character;
    EnemyRobotActionController& m_Action;
    std::weak_ptr<CharacterBase> m_Target;
};
