#pragma once

#include <random>
#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"
#include <SimpleMath.h>

struct StageCollisionData;
class EnemyRobotBase;
class EnemyRobotActionControllerBase;

/// 進む先を調べる時の許容範囲。距離はワールド単位。
struct EnemyStepLimits
{
    // どれだけ先を調べるか。
    float ProbeDistance = 0.0f;
    // 壁に削られてもよい水平距離。これを超えたら壁に塞がれたとみなす。
    float WallTolerance = 0.0f;
    // 着地面を探し始める、足元からの高さ。
    float GroundProbeHeight = 0.0f;
    // 前方の着地面まで許容する落差。
    float MaxDropHeight = 0.0f;
};

enum class EnemyStepResult { Clear, WallBlocked, NoGround };

/// 地上の敵が direction（水平の単位方向）へ進めるか。壁を先に見て、次に歩ける着地面が自分の区域の中にあるかを見る。
EnemyStepResult CheckEnemyStep(const EnemyRobotBase& character, const StageCollisionData& collision,
    const DirectX::SimpleMath::Vector3& direction, const EnemyStepLimits& limits);

/// 地上の AI が共通で使う、出手を待つ間に標的の周りを回る動き。回る向きを持つ。
/// 足元とほぼ同じ高さの場所だけを歩き、高台からは降りない。いつ回るかは AI が決める。円の半径と速さは持ち主の EnemyRobotWaitingSettings から読む。
class EnemyWalkAroundTarget final
{
public:
    /// 引数は全て借用する。持ち主の AI より長く生存すること。
    EnemyWalkAroundTarget(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action);

    /// 回る間は毎フレーム呼び、標的を向いたままの横歩きを行動層へ要求する。どちら向きにも進めなければその場で待つ。
    void Update(const StageCollisionData& collision, const EnemyTargetSight& sight);

private:
    const EnemyRobotBase& m_Character;
    EnemyRobotActionControllerBase& m_Action;
    // 回る向き。+1 か -1。
    float m_DirectionSign = (std::random_device{}() & 1u) ? 1.0f : -1.0f;
};
