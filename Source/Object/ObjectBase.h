#pragma once

#include <algorithm>
#include <atomic>
#include <memory>
#include <span>
#include <utility>
#include <vector>
#include "Collision/CollisionEvent.h"
#include "Object/Transform.h"

class CameraInteractionState;
class ObjectManager;

// Game が投影と GPU 状態を切り替える描画順序。
// WorldOverlay は Tone Mapping 後も 3D の深度を使う操作用表示。
enum class RenderLayer { World3D, WorldTransparent, WorldOverlay, UI };

// 各オブジェクトが振る舞いとワールド座標の Collider を所有する。
// 付属するオブジェクト（予告表示など）を自分の Initialize で作れるよう、weak_from_this() で自分を所有者として渡せる。
class ObjectBase : public std::enable_shared_from_this<ObjectBase>
{
public:
    virtual ~ObjectBase() = 0;
    ObjectBase(const ObjectBase&) = delete;
    ObjectBase& operator=(const ObjectBase&) = delete;

    virtual void Update(float deltaTime) { (void)deltaTime; }
    // 管理側の更新入口。通常はゲーム時間だけ使い、UI や混在するオブジェクトだけが選び直す。
    virtual void UpdateFrame(float gameDeltaTime, float realDeltaTime)
    { (void)realDeltaTime; Update(gameDeltaTime); }
    virtual void Draw() {}
    virtual bool IsShadowCaster() const { return GetRenderLayer() == RenderLayer::World3D; }
    // 各具体オブジェクトが持つ幾何だけを提出する。更新・UI・エフェクトは実行しない。
    virtual void DrawShadow() {}
    virtual RenderLayer GetRenderLayer() const { return RenderLayer::World3D; }
    // 本フレームの全接触を見て、同じ添字の採否・優先度だけを返す。Exit は含まない。
    // 全オブジェクトの判定後に通知するため、ここでは自身・相手の状態変更や効果の実行をしない。
    virtual void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
    { (void)events; (void)responses; }
    // 既存オブジェクト用。採用された通常の Enter / Stay の既定処理から呼び出す。
    // ownCollider は写しのため、自身のどの Collider かは ownColliderId で見分ける。
    virtual void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
    { (void)other; (void)ownColliderId; (void)ownCollider; (void)otherCollider; }
    virtual void OnCollisionEnter(const CollisionEvent& event)
    {
        if (event.Other)
        {
            OnCollision(*event.Other, event.OwnColliderId, event.OwnCollider, event.OtherCollider);
        }
    }
    virtual void OnCollisionStay(const CollisionEvent& event)
    {
        if (event.Other)
        {
            OnCollision(*event.Other, event.OwnColliderId, event.OwnCollider, event.OtherCollider);
        }
    }
    virtual void OnCollisionExit(const CollisionEvent& event) { (void)event; }
    // Trigger は接触通知専用。通常の衝突やダメージ処理へ自動転送しない。
    virtual void OnTriggerEnter(const CollisionEvent& event) { (void)event; }
    virtual void OnTriggerStay(const CollisionEvent& event) { (void)event; }
    virtual void OnTriggerExit(const CollisionEvent& event) { (void)event; }

    // 3D 画面でカメラと関わる物体（避障・遮蔽・距離フェード）だけがオーバーライドする。
    // UI・スプライト・軌跡などは持たないので、既定の nullptr のままにして、カメラ側は何もしない。
    virtual CameraInteractionState* GetCameraInteractionState() { return nullptr; }
    std::uint64_t GetId() const { return m_Id; }
    Transform& GetTransform() { return m_Transform; }
    const Transform& GetTransform() const { return m_Transform; }
    // 外部からの編集では、派生オブジェクトが座標と依存データを一緒に更新する。
    virtual void SetTransform(const Transform& transform) { m_Transform = transform; }
    bool IsActive() const { return m_IsActive && !m_IsDestroyRequested; }
    virtual void SetActive(bool isActive) { m_IsActive = isActive; }
    bool IsDestroyRequested() const { return m_IsDestroyRequested; }
    std::vector<Collider>& GetColliders() { return m_Colliders; }
    const std::vector<Collider>& GetColliders() const { return m_Colliders; }
    // 参照は配列の変更で無効になり得るため、継続して識別する時は Id を保存する。
    Collider& AddCollider(Collider collider)
    { return m_Colliders.emplace_back(std::move(collider)); }
    void RemoveCollider(ColliderId id)
    { std::erase_if(m_Colliders, [id](const Collider& collider) { return collider.GetId() == id; }); }
    Collider* FindCollider(ColliderId id)
    {
        for (Collider& collider : m_Colliders)
        {
            if (collider.GetId() == id)
            {
                return &collider;
            }
        }
        return nullptr;
    }
    const Collider* FindCollider(ColliderId id) const
    {
        for (const Collider& collider : m_Colliders)
        {
            if (collider.GetId() == id)
            {
                return &collider;
            }
        }
        return nullptr;
    }

protected:
    ObjectBase() = default;

private:
    friend class ObjectManager;
    // アドレスの再利用と区別するため、オブジェクトの寿命ごとに新しい Id を割り当てる。
    inline static std::atomic<std::uint64_t> s_NextId{1};
    const std::uint64_t m_Id = s_NextId.fetch_add(1, std::memory_order_relaxed);
    Transform m_Transform;
    std::vector<Collider> m_Colliders;
    bool m_IsActive = true;
    bool m_IsDestroyRequested = false;
};

inline ObjectBase::~ObjectBase() = default;
