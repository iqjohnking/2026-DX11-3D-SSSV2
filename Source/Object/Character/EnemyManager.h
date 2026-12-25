#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

class BulletManager;
class ObjectManager;
class Transform;

/// 生成できる敵の種類。増やす時は、EnemyManager の Spawn と PreloadResources に足す。
/// 種類ごとの性質は、それぞれのクラスが EnemyRobotTraits で決める。
enum class EnemyRobotType { Melee, Ranged, Flying, Boss };

/// 場面の敵を生成・登録・削除する。Game が持ち、場面の切り替えで作り直す。
/// 敵の生成はすべてここを通す（配置の読み込み、編集、演出）。敵の本体は ObjectManager と共同で持つ。
class EnemyManager final
{
public:
    struct Entry
    {
        /// 生成時に付けた名前。配置の id や演出が敵を探すのに使う。空でもよい。
        std::string Id;
        std::shared_ptr<EnemyRobotBase> Enemy;
    };
    /// enemyId は打倒された敵のオブジェクト番号、id は生成時の名前。
    using DefeatListener = std::function<void(std::uint64_t enemyId, const std::string& id)>;

    EnemyManager(ObjectManager& objects, BulletManager& bullets);
    EnemyManager(const EnemyManager&) = delete;
    EnemyManager& operator=(const EnemyManager&) = delete;

    /// その種類が使う素材を、生成する前に読んでおく。読み込みのスレッドから呼べる。
    static bool PreloadResources(EnemyRobotType type, const std::atomic_bool& cancelled, std::string& error);
    /// 敵を作って初期化し、世界へ追加する。失敗時は nullptr を返し、error に理由を入れる。
    std::shared_ptr<EnemyRobotBase> Spawn(const std::string& id, EnemyRobotType type,
        std::weak_ptr<CharacterBase> target, const Transform& world, std::string& error);
    /// 世界から取り除く。一覧からは EndFrame で外れる。
    void Remove(EnemyRobotBase& enemy);
    /// 名前で探す。削除待ちの敵は返さない。
    std::shared_ptr<EnemyRobotBase> Find(const std::string& id) const;
    /// 登録中の敵。削除待ちの敵も EndFrame までは含むため、使う側で IsDestroyRequested を確かめる。
    const std::vector<Entry>& GetEntries() const { return m_Entries; }

    /// 打倒の通知先を一つ設定する。既に生成した敵にも効く。
    void SetDefeatListener(DefeatListener listener) { m_DefeatListener = std::move(listener); }
    /// false にすると全ての敵の行動を中断して AI を止める。後から生成した敵にも同じ状態を適用する。
    void SetCombatEnabled(bool isEnabled);
    bool IsCombatEnabled() const { return m_IsCombatEnabled; }
    /// 標的に気付いた敵が感嘆符を出す秒数。後から生成した敵にも適用する。設定しなければ感嘆符も待ち時間もない。
    void SetAlertSeconds(float seconds);
    /// 名前の敵に行動を始めさせる。敵がいないか、今は始められない行動なら false。
    bool Command(const std::string& id, EnemyRobotBase::ActionState state);

    /// 出手の順番が空いているか。近接と射撃（浮遊を含む）の組ごとに、同時に出手できるのは一体。
    bool CanTakeTurn(const EnemyRobotBase& self) const;

    /// ObjectManager が削除を反映した後に呼び、消えた敵を一覧から外す。
    void EndFrame();

private:
    ObjectManager& m_Objects;
    BulletManager& m_Bullets;
    std::vector<Entry> m_Entries;
    DefeatListener m_DefeatListener;
    bool m_IsCombatEnabled = true;
    float m_AlertSeconds = 0.0f;
};
