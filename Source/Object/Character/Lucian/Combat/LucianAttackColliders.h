#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "Collision/AttackSettings.h"
#include "Collision/Collider.h"
#include "Object/Character/HitTargetRecord.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Data/LucianCharacterData.h"

class ObjectBase;
class Transform;
class LucianSword;

/// Lucian の攻撃判定。剣・範囲（回転攻撃と反撃）・衝撃波・子機の光線の Collider の開閉と形、命中した相手の記録を持つ。
/// Collider は持ち主の ObjectBase に登録し、ここは Id で扱う。開閉の時機は Action制御が決め、命中した後の処理は Lucian が行う。
class LucianAttackColliders final
{
public:
    /// 命中した自分の Collider の働き。Launch は反撃の範囲で敵を浮かせるだけ、Pull は空中反撃の範囲で敵を引き寄せるだけ、
    /// Area は範囲で攻撃を与える。
    enum class HitKind { None, Sword, Area, Launch, Pull, Shockwave, Beam };

    explicit LucianAttackColliders(ObjectBase& owner) : m_Owner(owner) {}

    /// 範囲と衝撃波の判定を無効な状態で登録する。剣の判定は有効な刀身を使える最初の更新で登録する。
    void Initialize(const LucianShockwaveSettings& airHeavyShockwave, const LucianShockwaveSettings& slamShockwave);

    /// フレームの開始時、前のフレームから開いている窓をこのフレームの判定に引き継ぐ。
    void BeginFrame() { m_Window.IsPassedThisFrame = m_Window.IsOpen; }
    /// HitboxOn。shape は今の Action の AttackShape。剣を振る形は剣身の太さが不正なら開かない。
    void OpenWindow(LucianActionTable::LucianAttackShape shape, const LucianActionSettings& settings);
    /// HitboxOff。このフレームの判定と軌跡は残す。
    void EndWindow() { m_Window.IsOpen = false; }
    /// 反撃の前半。捕まえた敵を浮かせるため、このフレームだけ範囲判定を出す。
    void BeginLaunch();
    /// 空中反撃の開始。範囲内の敵を引き寄せるため、このフレームだけ範囲判定を出す。
    void BeginPull();
    /// 次の判定更新で衝撃波を一度だけ有効にする。命中記録を消し、衝撃波は同じ相手に一度だけ当てる。
    /// 叩きつけは自身の設定、それ以外は空中重攻撃の設定を使う。
    void FireShockwave(LucianActionState actionState);
    /// 中断・着地・Actionの切替。窓と攻撃の Collider をすべて即座に閉じる。
    void Close();

    /// 判定窓と姿勢から剣・範囲・光線の判定を更新する。beam は光線が出ている間だけ値を持つ。activeAttack が nullptr なら両方とも閉じる。
    /// 衝撃波は独立して更新し、要求された場合だけ一フレーム有効にする。
    void Update(const AttackSettings* activeAttack, const Transform& transform, const BoundingCapsule& body,
        const LucianSword& sword, bool isOriginalSwordHidden, const LucianActionSettingsSet& actionSettings,
        const std::optional<BoundingCapsule>& beam);

    static void SetCounterAreaShape(Collider& area, bool isAirCounter, const Vector3& position, const BoundingCapsule& body,
        const LucianActionSettingsSet& settings);
    HitKind GetHitKind(ColliderId ownColliderId) const;
    // 今の窓が剣を振る形か。命中効果を剣の振りの向きで出すかに使う。
    bool IsSwordSwung() const { return LucianActionTable::IsSwordSwung(m_Window.Shape); }
    /// 剣を振る判定窓が引く軌跡の名前。引かないときは空。窓が閉じても、そのフレームに判定が有効だった場合は名前を返す。
    std::string_view GetTrailStyleName() const;

    /// 同じ攻撃で命中済みの相手。actionInstanceId が前回と違えば先に消す。
    HitTargetRecord& GetHitTargets(std::uint64_t actionInstanceId);
    void ClearHitTargets() { m_HitTargets.Clear(); }
    /// 反撃で浮かせた敵の ID を記録する。空中攻撃に移る場合は浮遊を維持し、それ以外の終了では浮遊を解除する。
    HitTargetRecord& GetLiftedTargets() { return m_LiftedTargets; }
    /// 空中反撃で引き寄せた敵の ID。連続斬りの命中記録とは分け、同じ敵を一度だけ引き寄せる。
    HitTargetRecord& GetPulledTargets() { return m_PulledTargets; }

private:
    enum class AreaMode { Launch, Pull, Damage };
    struct Window
    {
        LucianActionTable::LucianAttackShape Shape = LucianActionTable::LucianAttackShape::None;
        AreaMode Mode = AreaMode::Damage;
        float SwordRadius = 0.0f;
        std::string TrailStyleName;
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
    // 衝撃波の範囲判定。Shockwave イベントの次の判定更新で、一フレームだけ開く。
    ColliderId m_ShockwaveColliderId = 0;
    ColliderId m_BeamColliderId = 0;
    LucianShockwaveSettings m_AirHeavyShockwave{};
    LucianShockwaveSettings m_SlamShockwave{};
    // 次の判定更新で開く衝撃波。上の二つのどちらかを指し、待っていなければ nullptr。
    const LucianShockwaveSettings* m_PendingShockwave = nullptr;
    Window m_Window;
    HitTargetRecord m_LiftedTargets;
    HitTargetRecord m_PulledTargets;
    // 命中したオブジェクト Id を記録し、同じ攻撃での連続命中を防ぐ。
    std::uint64_t m_HitActionInstanceId = 0;
    HitTargetRecord m_HitTargets;
};
