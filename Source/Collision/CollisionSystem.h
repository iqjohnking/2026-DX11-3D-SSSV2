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
    StageCollisionData CollectStageCollision() const;
    bool RaycastStage(const Segment& segment, float& outHitT) const;
    // カメラ避障用。CameraObstacle が Block の Stage だけを調べ、最も近い交点の割合を返す。
    bool RaycastCameraBlock(const Segment& segment, float& outHitT) const;
    // CameraObstacle が Fade の Stage Collider が、いずれかの視線に遮られているか。
    static bool IsCameraOccluding(const Collider& collider, std::span<const Segment> segments);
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
    void Notify(CollisionPair& pair, CollisionEventType type, ObjectBase& receiver, ObjectBase* other, bool isFirst);
    ObjectManager& m_Objects;
    std::vector<CollisionPair> m_Pairs;
    bool m_IsUpdating = false;
    std::vector<SweptAttack> m_SweptAttacks;
    std::unordered_map<std::uint64_t, Vector3> m_BodyStartPositions;
};
