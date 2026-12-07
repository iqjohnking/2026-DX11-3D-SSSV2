#include "Object/ObjectManager.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#if defined(_DEBUG)
#include <unordered_map>
#endif
#include <vector>

#include "Camera/Camera.h"

namespace
{
    // 登録済みまたは登録待ちの一覧に、同じオブジェクトがあるか。
    bool IsContained(const std::vector<std::shared_ptr<ObjectBase>>& objects, const ObjectBase* target)
    {
        for (const std::shared_ptr<ObjectBase>& entry : objects)
        {
            if (entry.get() == target) return true;
        }
        return false;
    }
}

// ===== 準備 =====

std::shared_ptr<ObjectManager> ObjectManager::GetInstance()
{
    static const std::shared_ptr<ObjectManager> instance = std::shared_ptr<ObjectManager>(new ObjectManager());
    return instance;
}

void ObjectManager::ApplyPendingObjects()
{
    EndFrame();
    m_Objects.reserve(m_Objects.size() + m_PendingObjects.size());
    for (std::shared_ptr<ObjectBase>& object : m_PendingObjects)
    {
        m_Objects.push_back(std::move(object));
    }
    m_PendingObjects.clear();
}

// ===== 毎フレーム =====

void ObjectManager::Update(float gameDeltaTime, float realDeltaTime)
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
    {
        if (object->IsActive())
        {
            object->SynchronizeInheritedTransform();
            object->UpdateFrame(gameDeltaTime, realDeltaTime);
        }
    }
}

void ObjectManager::Draw(RenderLayer layer, const Camera& camera)
{
    if (layer == RenderLayer::WorldTransparent || layer == RenderLayer::WorldOverlay)
    {
        // 半透明は深度を書かないため、カメラの視線方向で奥から手前へ描画する。
        std::vector<ObjectBase*> objects;
        for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        {
            if (object->IsActive() && object->GetRenderLayer() == layer)
            {
                objects.push_back(object.get());
            }
        }
        const DirectX::SimpleMath::Vector3 forward = camera.GetTarget() - camera.GetPosition();
        std::stable_sort(
            objects.begin(),
            objects.end(),
            [&](const ObjectBase* left, const ObjectBase* right)
        {
            return (left->GetRenderSortPosition() - camera.GetPosition()).Dot(forward) >
                   (right->GetRenderSortPosition() - camera.GetPosition()).Dot(forward);
        });
        for (ObjectBase* object : objects)
        {
            if (object->IsActive())
            {
                object->Draw();
            }
        }
        return;
    }
    // 通常の 3D と UI は追加順を維持する。UI は後のオブジェクトが上に重なる。
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
    {
        if (object->IsActive() && object->GetRenderLayer() == layer)
        {
            object->Draw();
        }
    }
}

void ObjectManager::DrawShadow()
{
    // 別の登録表を持たず、現在の世界に登録されたオブジェクトを毎回走査する。
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
    {
        if (object->IsActive() && object->GetRenderLayer() == RenderLayer::World3D && object->IsShadowCaster())
        {
            object->DrawShadow();
        }
    }
}

// ===== 細部 =====

ObjectBase& ObjectManager::Add(const std::shared_ptr<ObjectBase>& object)
{
    if (!object)
    {
        throw std::invalid_argument("ObjectManager::Add requires an object");
    }
    if (object->IsDestroyRequested())
    {
        throw std::invalid_argument("ObjectManager::Add cannot register a removed object");
    }
    if (IsContained(m_Objects, object.get()) || IsContained(m_PendingObjects, object.get()))
    {
        throw std::invalid_argument("ObjectManager::Add cannot register the same object twice");
    }
    m_PendingObjects.push_back(object);
    return *object;
}

void ObjectManager::Remove(ObjectBase& object)
{
    if (IsContained(m_Objects, &object) || IsContained(m_PendingObjects, &object))
    {
        object.m_IsDestroyRequested = true;
    }
}

bool ObjectManager::SetTransformParent(ObjectBase& child, const std::shared_ptr<ObjectBase>& parent, ReparentMode mode)
{
    if (child.IsDestroyRequested() || (!IsContained(m_Objects, &child) && !IsContained(m_PendingObjects, &child)))
    {
        return false;
    }
    if (parent && (parent->IsDestroyRequested() || !parent->m_Transform.CanParentSrt()))
    {
        return false;
    }
    if (parent && !IsContained(m_Objects, parent.get()) && !IsContained(m_PendingObjects, parent.get()))
    {
        return false;
    }
    for (std::shared_ptr<const ObjectBase> ancestor = parent; ancestor; ancestor = ancestor->GetTransformParent())
    {
        if (ancestor.get() == &child) return false;
    }
    const std::shared_ptr<ObjectBase> oldParent = child.m_TransformParent.lock();
    if (oldParent == parent) return true;
    if (mode == ReparentMode::KeepLocal)
    {
        const auto parentWorld = parent ? parent->GetWorldMatrix() : DirectX::SimpleMath::Matrix::Identity;
        if (!child.CanApplyWorldMatrix(Transform::ComposeMatrix(child.m_Transform.GetLocalMatrix(), parentWorld))) return false;
    }

    if (parent) parent->m_TransformChildren.reserve(parent->m_TransformChildren.size() + 1);
    const std::shared_ptr<const TransformNode> poseParent = parent ? std::shared_ptr<const TransformNode>(parent, &parent->m_Transform) : nullptr;
    if (mode == ReparentMode::KeepWorld)
    {
        if (!child.m_Transform.SetParentKeepingWorld(poseParent)) return false;
        const Transform oldParentWorld = oldParent ? oldParent->GetWorldTransform() : Transform{};
        const Transform newParentWorld = parent ? parent->GetWorldTransform() : Transform{};
        child.OnTransformParentChanged(oldParentWorld, newParentWorld);
    }
    else if (!child.m_Transform.SetParent(poseParent))
    {
        return false;
    }
    if (oldParent)
    {
        std::erase(oldParent->m_TransformChildren, &child);
    }
    child.m_TransformParent = parent;
    if (parent)
    {
        parent->m_TransformChildren.push_back(&child);
    }
    child.m_HasPendingParentChange = true;
    child.MarkTransformChanged();
    if (mode == ReparentMode::KeepLocal)
    {
        child.SynchronizeInheritedTransform();
    }
    return true;
}

#if defined(_DEBUG)
bool ObjectManager::ApplyTransformPlacements(std::span<const TransformPlacement> placements, std::string& error)
{
    if (placements.empty()) return true;

    using DirectX::SimpleMath::Matrix;
    struct Pose
    {
        const TransformPlacement* Placement = nullptr;
        Matrix World = Matrix::Identity;
        bool IsResolving = false;
        bool IsResolved = false;
        bool CanParentSrt = false;
        std::size_t AddedChildren = 0;
    };
    std::unordered_map<const ObjectBase*, Pose> poses;
    for (const auto* objects : {&m_Objects, &m_PendingObjects})
    {
        for (const std::shared_ptr<ObjectBase>& object : *objects)
        {
            poses.try_emplace(object.get());
        }
    }
    for (const TransformPlacement& placement : placements)
    {
        const auto child = poses.find(placement.Object);
        if (child == poses.end() || placement.Object->IsDestroyRequested() || child->second.Placement)
        {
            error = "Invalid or duplicate object in the transform edit.";
            return false;
        }
        child->second.Placement = &placement;
        if (placement.Parent)
        {
            const auto parent = poses.find(placement.Parent.get());
            if (parent == poses.end() || placement.Parent->IsDestroyRequested())
            {
                error = "The transform parent is unavailable.";
                return false;
            }
            ++parent->second.AddedChildren;
        }
    }
    const auto resolve = [&](auto&& self, const ObjectBase& object, Pose& pose) -> bool
    {
        if (pose.IsResolved) return true;
        if (pose.IsResolving)
        {
            error = "The transform edit would create a parent cycle.";
            return false;
        }
        pose.IsResolving = true;
        const TransformPlacement* placement = pose.Placement;
        const Matrix local = placement ? placement->Local.GetMatrix() : object.m_Transform.GetLocalMatrix();
        pose.CanParentSrt = placement ? Transform::CanParent(placement->Local.GetScale()) : object.m_Transform.CanParentLocalSrt();
        const std::shared_ptr<const ObjectBase> parent = placement ? placement->Parent : object.GetTransformParent();
        pose.World = local;
        if (parent)
        {
            const auto entry = poses.find(parent.get());
            if (entry == poses.end())
            {
                error = "The transform parent is unavailable.";
                return false;
            }
            if (!self(self, *parent, entry->second)) return false;
            if (!entry->second.CanParentSrt && !object.IsDestroyRequested())
            {
                error = "Object " + std::to_string(parent->GetId()) + " requires positive uniform scale to keep its children.";
                return false;
            }
            pose.CanParentSrt &= entry->second.CanParentSrt;
            pose.World = Transform::ComposeMatrix(local, entry->second.World);
        }
        if (object.m_RequiresUpright && !object.IsDestroyRequested() && !Transform::IsUpright(pose.World))
        {
            error = "Object " + std::to_string(object.GetId()) + " must stay upright.";
            return false;
        }
        pose.IsResolved = true;
        return true;
    };
    for (auto& [object, pose] : poses)
    {
        if (!resolve(resolve, *object, pose)) return false;
    }
    for (const TransformPlacement& placement : placements)
    {
        if (placement.Parent)
        {
            const std::size_t added = poses.at(placement.Parent.get()).AddedChildren;
            placement.Parent->m_TransformChildren.reserve(placement.Parent->m_TransformChildren.size() + added);
        }
    }
    // 最終形は検証済み。付け替える枝を先に外し、途中の階層を検証や回呼に見せない。
    for (const TransformPlacement& placement : placements)
    {
        ObjectBase& object = *placement.Object;
        if (const std::shared_ptr<ObjectBase> parent = object.m_TransformParent.lock())
        {
            std::erase(parent->m_TransformChildren, &object);
        }
        object.m_TransformParent.reset();
        object.m_Transform.SetParent(nullptr);
        object.m_Transform.SetLocalTransform(placement.Local);
    }
    for (const TransformPlacement& placement : placements)
    {
        ObjectBase& object = *placement.Object;
        if (placement.Parent)
        {
            object.m_Transform.SetParent(std::shared_ptr<const TransformNode>(placement.Parent, &placement.Parent->m_Transform));
            object.m_TransformParent = placement.Parent;
            placement.Parent->m_TransformChildren.push_back(&object);
        }
        object.m_HasPendingParentChange = true;
        object.MarkTransformChanged();
    }
    for (const TransformPlacement& placement : placements)
    {
        if (!placement.IsPlacementEdit) continue;
        ObjectBase& object = *placement.Object;
        object.m_LastParentWorld = placement.Parent ? placement.Parent->GetWorldMatrix() : Matrix::Identity;
        object.m_HasPendingParentChange = false;
        object.m_HasStageTransformChange = false;
        object.OnTransformApplied();
    }
    return true;
}

void ObjectManager::CancelPendingObjectsFrom(std::size_t first)
{
    for (std::size_t index = first; index < m_PendingObjects.size(); ++index)
    {
        m_PendingObjects[index]->m_IsDestroyRequested = true;
    }
}

void ObjectManager::SynchronizeTransforms()
{
    for (const auto* objects : {&m_Objects, &m_PendingObjects})
    {
        for (const std::shared_ptr<ObjectBase>& object : *objects)
        {
            if (object->IsActive()) object->SynchronizeInheritedTransform();
        }
    }
}
#endif

ObjectBase* ObjectManager::FindObject(std::uint64_t id) const
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
    {
        if (object->GetId() == id)
        {
            return object.get();
        }
    }
    return nullptr;
}

void ObjectManager::Clear()
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
    {
        object->m_IsDestroyRequested = true;
    }
    for (const std::shared_ptr<ObjectBase>& object : m_PendingObjects)
    {
        object->m_IsDestroyRequested = true;
    }
    EndFrame();
}

void ObjectManager::EndFrame()
{
    // Update と衝突通知が完了してから、管理側の共有所有権を解放する。
    const auto destroyed = [](const std::shared_ptr<ObjectBase>& object) { return object->IsDestroyRequested(); };
    // 解放前に親を外し、子のワールド姿勢をそのままローカルに移す。
    for (const auto* objects : {&m_Objects, &m_PendingObjects})
    {
        for (const std::shared_ptr<ObjectBase>& object : *objects)
        {
            if (const std::shared_ptr<ObjectBase> parent = object->m_TransformParent.lock())
            {
                if (parent->IsDestroyRequested() || object->IsDestroyRequested())
                {
                    object->m_Transform.SetParentKeepingWorld(nullptr);
                    object->OnTransformParentChanged(parent->GetWorldTransform(), Transform{});
                    object->m_TransformParent.reset();
                    object->m_HasPendingParentChange = true;
                    object->MarkTransformChanged();
                    std::erase(parent->m_TransformChildren, object.get());
                }
            }
        }
    }
    std::erase_if(m_Objects, destroyed);
    std::erase_if(m_PendingObjects, destroyed);
}
