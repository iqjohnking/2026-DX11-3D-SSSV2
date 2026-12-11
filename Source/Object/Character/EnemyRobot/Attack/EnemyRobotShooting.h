#pragma once

#include <optional>
#include <string>
#include <SimpleMath.h>
#include "Object/Bullet/Definition/BulletPatternSettings.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"

class BulletManager;
class CharacterBase;

/// 射撃ロボットの一波の撃ち方。射撃設定と弾のパターンを持ち、正面を中心に扇へ並べた弾を BulletManager へ出す。
/// 銃口の位置と、仰角を合わせる標的の位置は持ち主が決める。
class EnemyRobotShooting final
{
public:
    /// bullets は同じ世界の弾。世界は持ち主より長く生きる。
    explicit EnemyRobotShooting(BulletManager& bullets) : m_Bullets(bullets) {}
    /// 射撃設定のパターンを読み、弾の外見が存在することを確認する。path は射撃設定を読んだファイルで、エラーの場所に使う。
    bool Initialize(const EnemyRobotShootingSettings& shooting, const char* path, std::string& error);
    /// AI が借用する。値は Initialize で入る。
    const EnemyRobotShootingSettings& GetSettings() const { return m_Settings; }
    const BulletPatternSettings& GetPattern() const { return m_Pattern; }
    /// 持ち主の正面へ一波を撃つ。muzzle はワールドの銃口。target が軌道の区域にいれば弾を軌道の面へ収める。
    /// aimTarget があれば、その位置への仰角を求め直して以後も保つ。空なら前の仰角のまま（地上型は常に 0）。
    /// 正面が水平に定まらなければ撃たずに false。
    bool FireWave(const CharacterBase& owner, DirectX::SimpleMath::Vector3 muzzle, const CharacterBase* target,
        const std::optional<DirectX::SimpleMath::Vector3>& aimTarget);

private:
    BulletManager& m_Bullets;
    EnemyRobotShootingSettings m_Settings;
    BulletPatternSettings m_Pattern;
    float m_ShotPitch = 0.0f;
};
