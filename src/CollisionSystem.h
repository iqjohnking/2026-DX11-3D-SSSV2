#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include "Collider.h"
#include "StageCollisionData.h"

class ObjectManager;
class ObjectBase;

// 最新の判定結果。所有権や物件ポインターを保存せず、Id と形状の写しを持つ。
// ShapeA/B は形状の写し。元 Collider の識別には ColliderA/B を使う。
struct CollisionPair
{
    std::uint64_t ObjectA;
    std::uint64_t ObjectB;
    ColliderId ColliderA;
    ColliderId ColliderB;
    Collider ShapeA;
    Collider ShapeB;
    bool Trigger;
    // 一方の回呼で無効化されても、未通知側に Stay を送らないための履歴。
    bool NotifiedA = false;
    bool NotifiedB = false;
};

// 共用 ObjectManager の物件から Collider を収集し、Enter / Stay / Exit を通知する。
class CollisionSystem final
{
public:
    static std::shared_ptr<CollisionSystem> GetInstance();
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    void Update();
    // 移動と相機が、現在の有効な地形だけを問い合わせる。
    StageCollisionData CollectStageCollision() const;
    bool RaycastStage(const Segment& segment, float& outHitT) const;
    // 通常の検索は Trigger も含む。移動用の検索では false を指定する。
    std::vector<ObjectBase*> Overlap(
        const Collider& collider,
        const ObjectBase* ignored = nullptr,
        bool includeTriggers = true) const;
    const std::vector<CollisionPair>& GetCollisionPairs() const { return m_Pairs; }

private:
    friend class Game;
    // Game が走査と通知の外の切替境界で呼び、前の物件との接触履歴を捨てる。
    void Clear();
    explicit CollisionSystem(ObjectManager& objects) : m_Objects(objects) {}
    enum class EventType { Enter, Stay, Exit };
    struct Entry
    {
        std::uint64_t Object;
        ColliderId Id;
        Collider Shape;
    };
    std::vector<Entry> CollectColliders() const;
    bool IsCurrentPairEnabled(const CollisionPair& pair) const;
    void Notify(CollisionPair& pair, EventType event);
    ObjectManager& m_Objects;
    std::vector<CollisionPair> m_Pairs;
    bool m_Updating = false;
};
