#pragma once

#include <vector>
#include "Collider.h"
#include "Transform.h"

class GameObjectCollection;

// Game が投影と GPU 状態を切り替える描画順序。
enum class RenderLayer { World3D, WorldTransparent, UI };

// 各物件が振る舞いとワールド座標の Collider を持つ。
class ObjectBase
{
public:
    virtual ~ObjectBase() = 0;
    ObjectBase(const ObjectBase&) = delete;
    ObjectBase& operator=(const ObjectBase&) = delete;

    virtual void Update(float deltaTime) { (void)deltaTime; }
    virtual void Draw() {}
    virtual RenderLayer GetRenderLayer() const { return RenderLayer::World3D; }
    // 判定結果だけを通知する。移動修正やダメージは派生物件が決める。
    virtual void OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
    { (void)other; (void)ownCollider; (void)otherCollider; }

    Transform& GetTransform() { return m_Transform; }
    const Transform& GetTransform() const { return m_Transform; }
    bool IsActive() const { return m_Active && !m_DestroyRequested; }
    void SetActive(bool active) { m_Active = active; }
    bool IsDestroyRequested() const { return m_DestroyRequested; }
    std::vector<Collider>& GetColliders() { return m_Colliders; }
    const std::vector<Collider>& GetColliders() const { return m_Colliders; }

protected:
    ObjectBase() = default;

private:
    friend class GameObjectCollection;
    Transform m_Transform;
    std::vector<Collider> m_Colliders;
    bool m_Active = true;
    bool m_DestroyRequested = false;
};

inline ObjectBase::~ObjectBase() = default;
