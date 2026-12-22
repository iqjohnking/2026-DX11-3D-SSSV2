#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "Collision/CollisionEvent.h"
#include "Collision/StageCollisionData.h"

class ObjectManager;
class ObjectBase;

namespace CharacterBodyPush
{
    struct Body;
}

/// 最新の判定結果。接触したオブジェクトは ID で記録し、その形状の写しを持つ。
/// ShapeA/B は形状の写し。元 Collider の識別には ColliderA/B を使う。
struct CollisionPair
{
    std::uint64_t ObjectA;
    std::uint64_t ObjectB;
    ColliderId ColliderA;
    ColliderId ColliderB;
    Collider ShapeA;
    Collider ShapeB;
    bool IsTrigger;
    // 採用した通知の履歴。未通知の接触には Stay / Exit を送らない。
    bool IsANotified = false;
    bool IsBNotified = false;
    bool IsSwept = false;
    float HitT = 1.0f;
};

/// 全接触の収集、オブジェクトごとの採否判定、通知を順に実行する。
class CollisionSystem final
{
public:
    static std::shared_ptr<CollisionSystem> GetInstance();
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    /// 球形弾の一フレーム分。判定時は CanHit だけを呼び、採用後に OnHit、最後に OnComplete を呼ぶ。
    struct SweptAttack
    {
        ColliderId Id = 0;
        std::uint64_t OwnerObjectId = 0; // 集合外の弾は 0。
        Segment Path{};
        float Radius = 0.0f;
        // 提出側が移動を止めるために RaycastStage で求めた結果を渡す。
        // 判定側はこれを使って、壁より奥の対象を命中から除く（地形を再度調べない）。
        // Path が地形（壁・床）に当たったか。
        bool IsHitStage = false;
        // 当たった位置の Path 上の割合。0 = StartPoint、1 = EndPoint、0.4 なら全体の 4 割の地点。
        // IsHitStage が false のときは 1。
        float StageT = 1.0f;
        AttackSettings Attack{};
        std::function<bool(const ObjectBase&, const Collider&)> CanHit;
        std::function<void(const CollisionEvent&)> OnHit;
        std::function<void()> OnComplete;
    };
    /// 弾の移動区間を登録し、次に実行される Update で判定する。
    /// Update 中の衝突コールバックから登録した分は、次のフレームへ持ち越す。
    void SubmitSweptAttack(SweptAttack attack);
    /// 全オブジェクトの移動前に呼ぶ。完全重合時の方向と、押せない者同士の移動制限に使う。
    void BeginFrame();
    /// オブジェクト移動後の形状を集め、接触を判定して通知する。
    /// @note 手順：有効な物体の有効な Collider を写す（Trigger でない Stage は除く） → 重なりと弾の移動区間から接触を作る → 前回の接触と比べて Exit・Enter・Stay を決める
    ///   → 物体ごとに ObjectBase::ResolveCollisions で採否と優先度を集める → 弾は最も手前の命中だけ残す
    ///   → Exit を先に、採用された接触を優先度の高い順に OnCollision*・OnTrigger* へ通知 → 弾の OnHit・OnComplete → キャラクターの押し合い。
    /// @note 判定は写した形状で行うので、通知中の変更は今回の判定を変えない。通知中に呼ばれた Update は何もせずに戻る。
    /// @note 通知先と相手は判定前に決める。Exit の相手が既に取り除かれていれば Other は nullptr。
    /// @see ObjectBase::ResolveCollisions
    void Update();
    /// 移動や AI が、現在の有効な地形だけを問い合わせる。
    /// 返す参照は共有キャッシュ。地形の姿勢変更後の問い合わせやフレーム外の問い合わせで内容が更新される。
    const StageCollisionData& CollectStageCollision() const;
    /// 線分の始点を含め、終点の手前までで最初に当たった地形を調べる。
    /// 命中時は true と線分上の割合を返す。終点だけで当たる場合を含め、命中なしなら false で outHitT は 1。
    bool RaycastStage(const Segment& segment, float& outHitT) const;
    /// XZ の真上から見た地形の表面の高さ。重なる場合は最も高い面。地形が無ければ nullopt。
    /// 地形は直近の BeginFrame の時点のもの。何度呼んでも集め直さない。
    /// 地形があれば outNormal にその面の法線を返す。無ければ outNormal は変えない。
    std::optional<float> FindTerrainHeight(float x, float z, Vector3& outNormal) const;
    /// 通常の検索は Trigger も含む。移動用の検索では false を指定する。
    std::vector<ObjectBase*> Overlap(
        const Collider& collider,
        const ObjectBase* ignored = nullptr,
        bool isTriggerIncluded = true) const;

private:
    friend class Game;
    // Game が走査と通知の外の切替境界で呼び、前のオブジェクトとの接触履歴を捨てる。
    void Clear();
    explicit CollisionSystem(ObjectManager& objects) : m_Objects(objects) {}
    struct Entry
    {
        std::uint64_t Object;
        ColliderId Id;
        Collider Shape;
        ObjectBase* Owner;
    };
    // isStageIncluded が false なら、Trigger でない地形を除く。接触の判定では地形の組み合わせが不要で、数だけが多いため。
    std::vector<Entry> CollectColliders(bool isStageIncluded) const;
    // 通知前に確定する一組の接触。定義は .cpp に置く。
    struct PendingPair;
    // Update の手順（呼び出し順）
    std::vector<CharacterBodyPush::Body> CollectBodies(const std::vector<Entry>& entries, std::unordered_set<ColliderId>& outPhysicalBodies);
    void AddOverlapPairs(const std::vector<Entry>& entries, const std::vector<SweptAttack>& sweeps,
        const std::unordered_set<ColliderId>& physicalBodies);
    void AddSweptPairs(const std::vector<Entry>& entries, const std::vector<SweptAttack>& sweeps);
    std::vector<PendingPair> BuildPendingPairs(std::vector<CollisionPair>& previousPairs,
        std::unordered_map<ColliderId, std::vector<std::size_t>>& outPendingBySweep);
    static void ResolveResponses(const std::vector<std::shared_ptr<ObjectBase>>& objects, std::vector<PendingPair>& pending);
    static void KeepNearestSweptHits(std::vector<PendingPair>& pending,
        const std::unordered_map<ColliderId, std::vector<std::size_t>>& pendingBySweep);
    void NotifyPending(std::vector<PendingPair>& pending, const std::vector<SweptAttack>& sweeps);
    static void CompleteSweeps(const std::vector<SweptAttack>& sweeps);
    // 通知先も回呼の前に確定する。
    static PendingPair MakePendingPair(const ObjectManager& objects, CollisionPair& pair, CollisionEventType type);
    // 全オブジェクトから有効な地形 Collider を集め、移動用の形状も作り直す。
    void RebuildStageCache() const;
    // フレーム中は地形を使い回し、親から受け継ぐ姿勢が変わったときだけ集め直す。
    void EnsureStageCache() const;
    void Notify(CollisionPair& pair, CollisionEventType type, ObjectBase& receiver, ObjectBase* other, bool isFirst);
    ObjectManager& m_Objects;
    std::vector<CollisionPair> m_Pairs;
    bool m_IsUpdating = false;
    // 地形の写し。移動と RaycastStage が読む。
    mutable StageCollisionData m_StageData;
    // m_StageData.Terrain と同じ順の外枠。Terrain の内容が変わったときだけ作り直す。
    mutable std::vector<BoundingBoxAABB> m_TerrainBounds;
    // Terrain に入らない形状（球・カプセルなど）の地形。RaycastStage だけが読む。
    mutable std::vector<Collider> m_OtherStageColliders;
    // 収集し直した地形が前回と同じかを比べるための写し。
    mutable std::vector<Collider> m_PreviousTerrain;
    mutable std::uint64_t m_CachedStageTransformRevision = 0;
    bool m_IsStageCached = false;
    std::vector<HeightfieldCollider> m_Heightfields;
    std::vector<SweptAttack> m_SweptAttacks;
    std::unordered_map<std::uint64_t, Vector3> m_BodyStartPositions;
};
