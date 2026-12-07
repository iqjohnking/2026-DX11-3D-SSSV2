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
    Transform GetLocalTransform() const { return m_Transform.GetLocalTransform(); }
    std::shared_ptr<const ObjectBase> GetTransformParent() const { return m_TransformParent.lock(); }
    Transform GetWorldTransform() const { return m_Transform.GetWorldTransform(); }
    DirectX::SimpleMath::Matrix GetWorldMatrix() const { return m_Transform.GetWorldMatrix(); }
    DirectX::SimpleMath::Vector3 GetWorldPosition() const { return m_Transform.GetWorldPosition(); }
    virtual DirectX::SimpleMath::Vector3 GetRenderSortPosition() const { return GetWorldPosition(); }
    DirectX::SimpleMath::Vector3 GetWorldRotation() const { return GetWorldTransform().GetRotation(); }
    DirectX::SimpleMath::Vector3 GetWorldScale() const { return GetWorldTransform().GetScale(); }
    void SetLocalPosition(const DirectX::SimpleMath::Vector3& position)
    {
        if (position == m_Transform.GetLocalPosition()) return;
        m_Transform.SetLocalPosition(position);
        MarkTransformChanged();
    }
    void SetWorldPosition(const DirectX::SimpleMath::Vector3& position)
    {
        SetLocalPosition(m_Transform.ToLocalPosition(position));
    }
    bool SetLocalRotation(const DirectX::SimpleMath::Vector3& rotation)
    {
        if (rotation == GetLocalTransform().GetRotation()) return true;
        Transform local = GetLocalTransform();
        local.SetRotation(rotation);
        if (!CanApplyLocalTransform(local)) return false;
        m_Transform.SetLocalTransform(local);
        MarkTransformChanged();
        return true;
    }
    bool SetLocalScale(const DirectX::SimpleMath::Vector3& scale)
    {
        if (!m_TransformChildren.empty() && !Transform::CanParent(scale)) return false;
        if (scale != GetLocalTransform().GetScale())
        {
            Transform local = GetLocalTransform();
            local.SetScale(scale);
            m_Transform.SetLocalTransform(local);
            MarkTransformChanged();
        }
        return true;
    }
    bool SetWorldRotation(const DirectX::SimpleMath::Vector3& rotation)
    {
        if (const std::shared_ptr<const TransformNode> parent = m_Transform.GetParent())
        {
            Transform world;
            world.SetRotation(rotation);
            return SetLocalRotation(Transform::RelativeTo(world, parent->GetWorldTransform()).GetRotation());
        }
        return SetLocalRotation(rotation);
    }
    bool SetWorldScale(const DirectX::SimpleMath::Vector3& scale)
    {
        DirectX::SimpleMath::Vector3 localScale = scale;
        if (const std::shared_ptr<const TransformNode> parent = m_Transform.GetParent())
        {
            localScale /= parent->GetWorldTransform().GetScale().x;
        }
        return SetLocalScale(localScale);
    }
    // 配置変更時は、座標に依存する各オブジェクトの状態も更新する。
    bool SetLocalTransform(const Transform& transform)
    {
        if (!m_TransformChildren.empty() && !Transform::CanParent(transform.GetScale())) return false;
        if (!CanApplyLocalTransform(transform)) return false;
        m_Transform.SetLocalTransform(transform);
        OnTransformApplied();
        MarkTransformChanged();
        m_HasStageTransformChange = false;
        return true;
    }
    bool SetWorldTransform(const Transform& transform)
    {
        if (const std::shared_ptr<const TransformNode> parent = m_Transform.GetParent())
        {
            return SetLocalTransform(Transform::RelativeTo(transform, parent->GetWorldTransform()));
        }
        return SetLocalTransform(transform);
    }
    // 親だけが動いたときも、問い合わせ前にワールド座標の派生データをそろえる。
    static std::uint64_t GetStageTransformRevision() { return s_StageTransformRevision; }
    bool HasStageColliders() const { return m_HasStageColliders; }
    bool SynchronizeInheritedTransform()
    {
        using DirectX::SimpleMath::Matrix;
        Matrix parentWorld = Matrix::Identity;
        if (const std::shared_ptr<const TransformNode> parent = m_Transform.GetParent())
        {
            parentWorld = parent->GetWorldMatrix();
        }
        if (!m_HasPendingParentChange && !m_HasStageTransformChange && parentWorld == m_LastParentWorld) return false;
        m_HasPendingParentChange = false;
        m_LastParentWorld = parentWorld;
        OnInheritedTransformChanged();
        m_HasStageTransformChange = false;
        return true;
    }

    bool IsActive() const { return m_IsActive && !m_IsDestroyRequested; }
    virtual void SetActive(bool isActive) { m_IsActive = isActive; }
    bool IsDestroyRequested() const { return m_IsDestroyRequested; }
    std::vector<Collider>& GetColliders() { return m_Colliders; }
    const std::vector<Collider>& GetColliders() const { return m_Colliders; }
    // 参照は配列の変更で無効になり得るため、継続して識別する時は Id を保存する。
    Collider& AddCollider(Collider collider)
    {
        m_HasStageColliders |= collider.type == ColliderType::Stage;
        return m_Colliders.emplace_back(std::move(collider));
    }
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
    void RequireUprightTransform() { m_RequiresUpright = true; }
    // 演出が持つモデル行列を分解せず、物体と同じ階層の姿勢として使う。
    void SetWorldPoseMatrix(const DirectX::SimpleMath::Matrix& world)
    {
        if (!CanApplyWorldMatrix(world)) return;
        m_Transform.SetWorldMatrix(world);
        MarkTransformChanged();
    }
    virtual void OnTransformApplied() {}
    virtual void OnInheritedTransformChanged() { OnTransformApplied(); }
    virtual void OnTransformParentChanged(const Transform& oldParentWorld, const Transform& newParentWorld)
    { (void)oldParentWorld; (void)newParentWorld; }

private:
    friend class ObjectManager;
    bool CanApplyLocalTransform(const Transform& local) const
    {
        if (!m_RequiresUpright && m_TransformChildren.empty()) return true;
        using DirectX::SimpleMath::Matrix;
        if (const std::shared_ptr<const TransformNode> parent = m_Transform.GetParent())
        {
            return CanApplyWorldMatrix(Transform::ComposeMatrix(local.GetMatrix(), parent->GetWorldMatrix()));
        }
        return CanApplyWorldMatrix(local.GetMatrix());
    }
    bool CanApplyWorldMatrix(const DirectX::SimpleMath::Matrix& world) const
    {
        if (m_RequiresUpright && !Transform::IsUpright(world)) return false;
        for (const ObjectBase* child : m_TransformChildren)
        {
            // ObjectManager が物体を解放する前に必ず親子関係を外す。
            if (!child->CanApplyWorldMatrix(Transform::ComposeMatrix(child->m_Transform.GetLocalMatrix(), world))) return false;
        }
        return true;
    }
    void MarkTransformChanged()
    {
        m_HasStageTransformChange |= m_HasStageColliders;
        if (m_HasStageColliders || !m_TransformChildren.empty())
        {
            ++s_StageTransformRevision;
        }
    }
    // アドレスの再利用と区別するため、オブジェクトの寿命ごとに新しい Id を割り当てる。
    inline static std::atomic<std::uint64_t> s_NextId{1};
    inline static std::uint64_t s_StageTransformRevision = 0;
    const std::uint64_t m_Id = s_NextId.fetch_add(1, std::memory_order_relaxed);
    TransformNode m_Transform;
    std::weak_ptr<ObjectBase> m_TransformParent;
    std::vector<ObjectBase*> m_TransformChildren;
    bool m_RequiresUpright = false;
    bool m_HasPendingParentChange = false;
    bool m_HasStageColliders = false;
    bool m_HasStageTransformChange = false;
    DirectX::SimpleMath::Matrix m_LastParentWorld = DirectX::SimpleMath::Matrix::Identity;
    std::vector<Collider> m_Colliders;
    bool m_IsActive = true;
    bool m_IsDestroyRequested = false;
};

inline ObjectBase::~ObjectBase() = default;
