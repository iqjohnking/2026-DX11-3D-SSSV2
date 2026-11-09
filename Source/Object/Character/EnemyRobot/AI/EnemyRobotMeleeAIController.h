#pragma once

#include <memory>
#include <optional>
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBase;
class EnemyRobotActionController;

// 近戦ロボットの AI。標的へ近づき、放電の開始を要求する。実行可否と動作の実行は行動層が判断する。
class EnemyRobotMeleeAIController final
{
public:
    using State = EnemyRobotActionState;
    EnemyRobotMeleeAIController(const EnemyRobotBase& character, EnemyRobotActionController& action, std::weak_ptr<CharacterBase> target);
    // 行動層の Update より先に毎フレーム呼ぶ。
    void Update();

private:
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    bool CanApproach(const DirectX::SimpleMath::Vector3& targetPosition, State moveState) const;
    bool IsTargetInElectricRange(const DirectX::SimpleMath::Vector3& targetPosition) const;
    const EnemyRobotBase& m_Character;
    EnemyRobotActionController& m_Action;
    std::weak_ptr<CharacterBase> m_Target;
};
