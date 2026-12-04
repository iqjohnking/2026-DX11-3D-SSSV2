#include "Object/ObjectManager.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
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
            return (left->GetTransform().GetPosition() - camera.GetPosition()).Dot(forward) >
                   (right->GetTransform().GetPosition() - camera.GetPosition()).Dot(forward);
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
    m_Objects.clear();
    m_PendingObjects.clear();
}

void ObjectManager::EndFrame()
{
    // Update と衝突通知が完了してから、管理側の共有所有権を解放する。
    const auto destroyed = [](const std::shared_ptr<ObjectBase>& object) { return object->IsDestroyRequested(); };
    std::erase_if(m_Objects, destroyed);
    std::erase_if(m_PendingObjects, destroyed);
}
