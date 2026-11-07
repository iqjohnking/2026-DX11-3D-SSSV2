#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>
#include <unordered_map>
#include "Collision/CollisionEvent.h"
#include "Collision/StageCollisionData.h"

class ObjectManager;
class ObjectBase;

// 最新の判定結果。所有権やオブジェクトポインターを保存せず、Id と形状の写しを持つ。
// ShapeA/B は形状の写し。元 Collider の識別には ColliderA/B を使う。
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

// 全接触の収集、オブジェクトごとの採否判定、通知を順に実行する。
class CollisionSystem final
{
public:
    static std::shared_ptr<CollisionSystem> GetInstance();
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    // 球形弾の一フレーム分。判定時は CanHit だけを呼び、採用後に OnHit、最後に OnComplete を呼ぶ。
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
    void SubmitSweptAttack(SweptAttack attack);
    // 全オブジェクトの移動前に呼ぶ。完全重合時の方向と、押せない者同士の移動制限に使う。
    void BeginFrame();
    void Update();
    // 移動とカメラが、現在の有効な地形だけを問い合わせる。
    // 返す参照は、フレーム中なら Update の終わりまで、フレーム外なら次にこの関数を呼ぶまで有効。
    const StageCollisionData& CollectStageCollision() const;
    bool RaycastStage(const Segment& segment, float& outHitT) const;
    // カメラ避障用。避障が有効な物体の Collider を調べ、最も近い交点の割合を返す。
    bool RaycastCameraBlock(const Segment& segment, float& outHitT, const ObjectBase* ignored) const;
    // 物体の Collider がいずれかの視線と交差するか。遮蔽を使う物体だけから呼ぶ。
    static bool IsCameraOccluding(const ObjectBase& object, std::span<const Segment> segments);
    // 通常の検索は Trigger も含む。移動用の検索では false を指定する。
    std::vector<ObjectBase*> Overlap(
        const Collider& collider,
        const ObjectBase* ignored = nullptr,
        bool isTriggerIncluded = true) const;
    const std::vector<CollisionPair>& GetCollisionPairs() const { return m_Pairs; }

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
    std::vector<Entry> CollectColliders() const;
    // 全オブジェクトから有効な地形 Collider を集め、移動用の形状も作り直す。
    void RebuildStageCache() const;
    // BeginFrame から Update の終わりまでは、BeginFrame で集めた地形を使い回す。
    // フレーム中は地形が動かないため。フレーム外（初期化・編集）では呼ぶたびに集め直す。
    void EnsureStageCache() const;
    void Notify(CollisionPair& pair, CollisionEventType type, ObjectBase& receiver, ObjectBase* other, bool isFirst);
    ObjectManager& m_Objects;
    std::vector<CollisionPair> m_Pairs;
    bool m_IsUpdating = false;
    // 地形の写し。RaycastStage は m_StageColliders を、移動は m_StageData を読む。
    mutable std::vector<Collider> m_StageColliders;
    mutable StageCollisionData m_StageData;
    bool m_IsStageCached = false;
    std::vector<SweptAttack> m_SweptAttacks;
    std::unordered_map<std::uint64_t, Vector3> m_BodyStartPositions;
};
