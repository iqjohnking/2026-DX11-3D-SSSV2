#pragma once

#include <memory>
#include <optional>
#include "EnemyRobotStates.h"
#include <SimpleMath.h>

class CharacterBase;
class EnemyRobotBase;
class EnemyRobotActionController;
struct EnemyRobotShootingSettings;

// 遠距離ロボットの AI。射程まで近づき、近すぎれば後退し、標的へ向いたら射撃する。
// 実行可否と動作の実行は行動層が判断する。
class EnemyRobotRangedAIController final
{
public:
    using State = EnemyRobotActionState;
    // shooting は持ち主が保持し、この AI より長く生存する設定を借用する。
    EnemyRobotRangedAIController(const EnemyRobotBase& character, EnemyRobotActionController& action,
        const EnemyRobotShootingSettings& shooting, std::weak_ptr<CharacterBase> target);
    // 行動層の Update より先に毎フレーム呼ぶ。
    void Update(float deltaTime);

private:
    std::optional<DirectX::SimpleMath::Vector3> FindTargetPosition() const;
    State SelectAction(const DirectX::SimpleMath::Vector3& toward, float distance) const;
    // 水平の単位方向へ、許容角度以内で向いているか。
    bool IsAimed(const DirectX::SimpleMath::Vector3& direction) const;
    const EnemyRobotBase& m_Character;
    EnemyRobotActionController& m_Action;
    const EnemyRobotShootingSettings& m_Shooting;
    std::weak_ptr<CharacterBase> m_Target;
    float m_CooldownRemaining = 0.0f;
};
