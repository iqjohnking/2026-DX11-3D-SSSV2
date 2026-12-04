#pragma once

#include <cstdint>
#include <optional>

#include "Collision/AttackSettings.h"
#include "Collision/Collider.h"
#include "Object/Character/HitTargetRecord.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Data/LucianCharacterData.h"

class ObjectBase;
class Transform;
class LucianSword;
struct BoundingCapsule;

// Lucian の攻撃判定。剣・範囲（回転攻撃と反撃）・着地爆発の Collider の開閉と形、命中した相手の記録を持つ。
// Collider は持ち主の ObjectBase に登録し、ここは Id で扱う。開閉の時機は Action制御が決め、命中した後の処理は Lucian が行う。
class LucianAttackColliders final
{
public:
    // 命中した自分の Collider の働き。Launch は反撃の範囲で敵を浮かせるだけ、Area は範囲で攻撃を与える。
    enum class HitKind { None, Sword, Area, Launch, Shockwave };

    explicit LucianAttackColliders(ObjectBase& owner) : m_Owner(owner) {}

    // 範囲と着地爆発の Collider を持ち主へ登録する。剣の Collider は最初に開く時に作る。
    void Initialize(const LucianAirHeavyShockwaveSettings& shockwave);

    // 前フレームの判定窓の記録を消す。毎フレームの最初に呼ぶ。
    void BeginFrame() { m_Window.IsPassedThisFrame = m_Window.IsOpen; }
    // HitboxOn。shape は今の Action の AttackShape。剣を振る形は剣身の太さが不正なら開かない。
    void OpenWindow(LucianActionTable::LucianAttackShape shape, const LucianActionSettings& settings);
    // HitboxOff。このフレームの判定と軌跡は残す。
    void EndWindow() { m_Window.IsOpen = false; }
    // 反撃の前半。捕まえた敵を浮かせるため、このフレームだけ範囲判定を出す。
    void BeginLaunch();
    // 着地爆発は同じ相手へ一度だけ当てる。前の攻撃の命中記録は引き継がない。
    void FireShockwave();
    // 中断・着地・Actionの切替。窓と攻撃の Collider をすべて即座に閉じる。
    void Close();

    // 剣・範囲・着地爆発の Collider を、このフレームの窓と姿勢から作る。activeAttack は今の Action が与える攻撃（無ければ nullptr）。
    void Update(const AttackSettings* activeAttack, const Transform& transform, const BoundingCapsule& body,
        const LucianSword& sword, bool isOriginalSwordHidden, const LucianActionSettingsSet& actionSettings);

    HitKind GetHitKind(ColliderId ownColliderId) const;
    // 今の窓が剣を振る形か。命中効果を剣の振りの向きで出すかに使う。
    bool IsSwordSwung() const { return LucianActionTable::IsSwordSwung(m_Window.Shape); }
    // 剣の軌跡の強さ。剣を振る形の窓が開いている間だけ値を持つ。
    std::optional<HitStrength> GetTrailStrength() const;

    // 同じ攻撃で命中済みの相手。actionInstanceId が前回と違えば先に消す。
    HitTargetRecord& GetHitTargets(std::uint64_t actionInstanceId);
    void ClearHitTargets() { m_HitTargets.Clear(); }
    // 反撃の Launch で浮かせた敵。中断時に浮遊を解除する。
    HitTargetRecord& GetLiftedTargets() { return m_LiftedTargets; }

private:
    enum class AreaMode { Launch, Damage };
    struct Window
    {
        LucianActionTable::LucianAttackShape Shape = LucianActionTable::LucianAttackShape::None;
        AreaMode Mode = AreaMode::Damage;
        float SwordRadius = 0.0f;
        HitStrength Strength = HitStrength::None;
        bool IsOpen = false;
        // 一フレームで開閉した窓も、そのフレームの衝突判定と軌跡へ渡す。
        bool IsPassedThisFrame = false;
        bool IsActive() const { return IsOpen || IsPassedThisFrame; }
    };

    void UpdateArea(const AttackSettings& attack, const Transform& transform, const BoundingCapsule& body,
        const LucianActionSettingsSet& actionSettings);
    void UpdateShockwave(const Transform& transform);

    ObjectBase& m_Owner;
    ColliderId m_SwordColliderId = 0;
    // 回転攻撃と反撃で共用する範囲判定。
    ColliderId m_AreaColliderId = 0;
    // 空中重攻撃の着地爆発の範囲判定。Shockwave イベントの次の判定更新で、一フレームだけ開く。
    ColliderId m_ShockwaveColliderId = 0;
    bool m_IsShockwavePending = false;
    LucianAirHeavyShockwaveSettings m_ShockwaveSettings{};
    Window m_Window;
    HitTargetRecord m_LiftedTargets;
    // 命中したオブジェクト Id を記録し、同じ攻撃での連続命中を防ぐ。
    std::uint64_t m_HitActionInstanceId = 0;
    HitTargetRecord m_HitTargets;
};
