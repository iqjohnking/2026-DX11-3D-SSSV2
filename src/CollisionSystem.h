#pragma once

#include <cstdint>
#include <vector>
#include "Collider.h"
#include "StageCollisionData.h"

class GameObjectCollection;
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

// SceneBase ごとに Collider を自動収集し、判定と Enter / Stay / Exit を通知する。
class CollisionSystem final
{
public:
    explicit CollisionSystem(GameObjectCollection& objects) : m_Objects(objects) {}
    CollisionSystem(const CollisionSystem&) = delete;
    CollisionSystem& operator=(const CollisionSystem&) = delete;

    void Update();
    // 移動と相機が、現在の有効な地形だけを問い合わせる。
    StageCollisionData CollectStageCollision() const;
    bool RaycastStage(const Segment& segment, float& outHitT) const;
    // 通常の検索は Trigger も含む。移動用の検索では false を指定する。
    std::vector<ObjectBase*> Overlap(const Collider& collider, const ObjectBase* ignored = nullptr,
                                    bool includeTriggers = true) const;
    const std::vector<CollisionPair>& GetCollisionPairs() const { return m_Pairs; }

private:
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
    GameObjectCollection& m_Objects;
    std::vector<CollisionPair> m_Pairs;
    bool m_Updating = false;
};
