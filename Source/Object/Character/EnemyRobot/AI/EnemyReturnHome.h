#pragma once

#include <limits>

class EnemyRobotBase;
class EnemyRobotActionControllerBase;
class EnemyTargetMemory;
struct EnemyTargetSight;

/// 標的を見失った敵を、配置された場所へ歩いて戻し、元の向きに戻す。どの AI も同じものを使う。
/// 経路は探さず、まっすぐ歩く。しばらく近づけなければ、その場で止まる。
class EnemyReturnHome final
{
public:
    /// 引数は全て借用する。持ち主の AI より長く生存すること。
    EnemyReturnHome(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory);

    /// 感知と感嘆符の待ちの後、標的に対する行動を選ぶ前に毎フレーム呼ぶ。
    /// 標的を覚えている間は何もせず false。追う時間が切れたらここで忘れ、戻る動きを行動層へ要求して true。
    bool Update(const EnemyTargetSight& sight, float deltaTime);

private:
    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    EnemyTargetMemory& m_Memory;
    // 今回戻り始めてから、一番近づいた時の残りの距離と、それから近づけていない秒数。
    float m_NearestDistance = std::numeric_limits<float>::max();
    float m_StuckSeconds = 0.0f;
};
