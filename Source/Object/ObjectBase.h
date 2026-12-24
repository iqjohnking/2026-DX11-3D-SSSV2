/// @file
/// @brief 世界のオブジェクトに共通する更新、描画、衝突通知の入口。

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

/// Game が投影と GPU 状態を切り替える描画順序。
/// WorldOverlay は Tone Mapping 後も 3D の深度を使う操作用表示。画面の UI は世界の物体ではなく、場面が DrawUI で描く。
enum class RenderLayer { World3D, WorldTransparent, WorldOverlay };

/// 各オブジェクトが振る舞いとワールド座標の Collider を所有する。
/// shared_ptr が管理するようになってから、weak_from_this() で付属オブジェクトに自分の弱参照を渡せる。
class ObjectBase : public std::enable_shared_from_this<ObjectBase>
{
public:
    virtual ~ObjectBase() = 0;
    ObjectBase(const ObjectBase&) = delete;
    ObjectBase& operator=(const ObjectBase&) = delete;

    virtual void Update(float deltaTime) { (void)deltaTime; }
    /// ObjectManager から呼ばれる更新入口。既定ではゲーム時間で Update を呼ぶ。実時間が必要な派生クラスは上書きする。
    virtual void UpdateFrame(float gameDeltaTime, float realDeltaTime)
    { (void)realDeltaTime; Update(gameDeltaTime); }
    virtual void Draw() {}
    virtual bool IsShadowCaster() const { return GetRenderLayer() == RenderLayer::World3D; }
    /// 影を落とす形状をシャドウマップの描画に渡す。既定では何も描かない。
    virtual void DrawShadow() {}
    virtual RenderLayer GetRenderLayer() const { return RenderLayer::World3D; }
    /// 自分を描く時に、先に描いた不透明物の色と深度を読むなら true。どれか一つでも要るフレームだけ、Game が半透明の描画前に写しを用意する。
    virtual bool IsSceneColorNeeded() const { return false; }
    /// このフレームで自分に届く Enter・Stay の候補を受け取り、採否と優先度を決める。
    /// @param[in] events 自分から見た候補。通常の衝突と Trigger の両方を含み、Exit は含まない。
    ///   Type は採用されたときに届く種類で、この側へ通知済みの接触なら Stay。弾の移動区間では Other が nullptr のことがある。
    /// @param[out] responses events と同じ長さで、同じ添字が同じ接触に対応する。最初は IsAccepted = true、Priority = 0。
    ///   書かなかった要素はそのまま採用になる。
    /// @note 一組の接触は両者が採用したときだけ通知する（無効などで呼ばれない側は採用扱い）。優先度は両者の大きい方を使い、
    ///   大きい組ほど先に通知する。同順位は判定時の並びを保つ。
    /// @note 弾の移動区間は、この後で最も手前の採用済みの通常衝突一つだけを残し、それより奥の Trigger も外す。採用しても通知されないことがある。
    /// @note 不採用にした接触は通知も Exit も起きず、通知済みの記録は残る。後のフレームで採用すると Stay として届く。
    /// @note 全オブジェクトの判定が終わってから通知するため、ここでは自分・相手の状態を変えず、効果も実行しない。効果は OnCollision*・OnTrigger* で行う。
    /// @note 登録済みで有効なオブジェクトだけが呼ばれる。候補がないフレームは呼ばれない。
    /// @see CollisionSystem::Update
    virtual void ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
    { (void)events; (void)responses; }
    /// 相手が登録済みの通常衝突（Trigger 以外）で、OnCollisionEnter・OnCollisionStay の既定処理から毎フレーム呼ばれる。
    /// @param other 相手。通知中だけ有効。効果の対象として状態を変えてよい。
    /// @param ownColliderId 自分の Collider の Id。下の Collider は写しなので、自分の実体は FindCollider(ownColliderId) で取る。
    /// @param[in] ownCollider 判定時に写した自分の形状。
    /// @param[in] otherCollider 判定時に写した相手の形状。
    /// @note 相手のない弾（event.Other が nullptr）の命中では呼ばれない。Enter と Stay を分けたいときは OnCollisionEnter・OnCollisionStay を上書きする。
    virtual void OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
    { (void)other; (void)ownColliderId; (void)ownCollider; (void)otherCollider; }
    /// 両者が採用した通常衝突を、この側で初めて通知するときに呼ぶ。既定では Other があれば OnCollision へ転送する。
    /// @param[in] event 自分から見た接触。参照と Other は通知中だけ有効。
    /// @note 通常の衝突になるのは、Hitbox と Hurtbox、弾の移動区間と Hurtbox の組み合わせ。Body 同士の重なりは通知しない。
    ///   弾の移動区間は接触の履歴を持たず、当たるたびに Enter で届く。
    /// @note 効果の実行や状態の変更（Remove、SetActive、Collider の変更、ObjectManager::Add など）はここで行ってよい。
    ///   このフレームで採用済みの他の通知は、それによって取り消されない。ここで提出した弾は次のフレームで判定する。
    virtual void OnCollisionEnter(const CollisionEvent& event)
    {
        if (event.Other)
        {
            OnCollision(*event.Other, event.OwnColliderId, event.OwnCollider, event.OtherCollider);
        }
    }
    /// この側へ通知済みの通常衝突が続き、このフレームも両者が採用したときに呼ぶ。既定では Other があれば OnCollision へ転送する。
    /// @param[in] event 自分から見た接触。参照と Other は通知中だけ有効。
    /// @note 効果を実行してよい時点と制約は OnCollisionEnter と同じ。不採用のフレームは呼ばれない。
    virtual void OnCollisionStay(const CollisionEvent& event)
    {
        if (event.Other)
        {
            OnCollision(*event.Other, event.OwnColliderId, event.OwnCollider, event.OtherCollider);
        }
    }
    /// この側へ通知済みだった通常衝突が、今回の判定でなくなったときに呼ぶ。採否に関係なく、Enter・Stay より先に届く。
    /// @param[in] event Type は Exit。形状は最後に接触したときの写し。相手が ObjectManager から取り除かれた後なら Other は nullptr なので、
    ///   相手は OtherObjectId で識別する。
    /// @note 自分が無効（SetActive(false) や削除要求の後）なら届かない。弾の移動区間には Exit がない。
    virtual void OnCollisionExit(const CollisionEvent& event) { (void)event; }
    /// どちらかの Collider が Trigger（Sensor または IsTriggerFlag）の接触を、この側で初めて通知するときに呼ぶ。
    /// @param[in] event 自分から見た接触。参照と Other は通知中だけ有効。弾の移動区間では Other が nullptr のことがある。
    /// @note Trigger は Collider の役割の組み合わせを問わず、同じオブジェクト内と、Trigger でない Stage を除く全ての重なりで起きる。
    ///   OnCollision や被弾処理へ自動転送しないので、必要な効果はここで行う。
    /// @note 採否、通知順、効果を実行してよい時点は OnCollisionEnter と同じ。弾の移動区間は当たるたびに Enter で届く。
    virtual void OnTriggerEnter(const CollisionEvent& event) { (void)event; }
    /// この側へ通知済みの Trigger の接触が続き、このフレームも両者が採用したときに呼ぶ。
    /// @param[in] event 自分から見た接触。参照と Other は通知中だけ有効。
    virtual void OnTriggerStay(const CollisionEvent& event) { (void)event; }
    /// この側へ通知済みだった Trigger の接触が終わったときに呼ぶ。採否に関係なく、Enter・Stay より先に届く。
    /// @param[in] event Type は Exit。相手が ObjectManager から取り除かれた後なら Other は nullptr。
    /// @note 自分が無効なら届かない。
    virtual void OnTriggerExit(const CollisionEvent& event) { (void)event; }

    /// カメラの衝突回避、遮蔽によるフェード、距離フェードの設定と状態を借用で返す。対象外の物体は nullptr。
    virtual CameraInteractionState* GetCameraInteractionState() { return nullptr; }
    std::uint64_t GetId() const { return m_Id; }
    /// 親があるときは親基準の姿勢。親がなければワールド姿勢と一致する。
    Transform GetLocalTransform() const { return m_Transform.GetLocalTransform(); }
    std::shared_ptr<const ObjectBase> GetTransformParent() const { return m_TransformParent.lock(); }
    /// 親の階層を合成したワールド座標の姿勢。
    Transform GetWorldTransform() const { return m_Transform.GetWorldTransform(); }
    DirectX::SimpleMath::Matrix GetWorldMatrix() const { return m_Transform.GetWorldMatrix(); }
    DirectX::SimpleMath::Vector3 GetWorldPosition() const { return m_Transform.GetWorldPosition(); }
#if defined(_DEBUG)
    /// 選択用にモデルのローカル外枠と描画行列を返す。
    virtual bool GetEditorModelBounds(BoundingBoxAABB&, DirectX::SimpleMath::Matrix&) const { return false; }
#endif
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
    /// 親子関係と直立の制約を満たすローカル姿勢を適用し、OnTransformApplied で当たり判定などを更新する。無効な姿勢は false。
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
    /// 親から受け継いだ姿勢の変化を子の衝突形状などへ反映する。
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
    /// 参照は配列の変更で無効になり得るため、継続して識別する時は Id を保存する。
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
    /// 演出用のワールド行列を分解せず、親があれば親基準の行列へ変換して保存する。階層の制約に合わなければ変更しない。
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
