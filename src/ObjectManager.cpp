#include "ObjectManager.h"

#include <algorithm>
#include <stdexcept>
#include "Camera.h"

std::shared_ptr<ObjectManager> ObjectManager::GetInstance()
{
    static const auto instance = std::shared_ptr<ObjectManager>(new ObjectManager());
    return instance;
}

ObjectBase& ObjectManager::Add(const std::shared_ptr<ObjectBase>& object)
{
    if (!object)
        throw std::invalid_argument("ObjectManager::Add requires an object");
    if (object->IsDestroyRequested())
        throw std::invalid_argument("ObjectManager::Add cannot register a removed object");
    const auto contains = [&](const std::vector<std::shared_ptr<ObjectBase>>& objects)
    {
        return std::any_of(objects.begin(), objects.end(), [&](const std::shared_ptr<ObjectBase>& entry) { return entry.get() == object.get(); });
    };
    if (contains(m_Objects) || contains(m_PendingObjects))
        throw std::invalid_argument("ObjectManager::Add cannot register the same object twice");
    m_PendingObjects.push_back(object);
    return *object;
}
void ObjectManager::Remove(ObjectBase& object)
{
    const auto owns = [&](const std::vector<std::shared_ptr<ObjectBase>>& objects)
    {
        return std::any_of(objects.begin(), objects.end(), [&](const std::shared_ptr<ObjectBase>& entry) { return entry.get() == &object; });
    };
    if (owns(m_Objects) || owns(m_PendingObjects))
        object.m_DestroyRequested = true;
}
ObjectBase* ObjectManager::FindObject(std::uint64_t id) const
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        if (object->GetId() == id) return object.get();
    return nullptr;
}
std::shared_ptr<ObjectBase> ObjectManager::FindSharedObject(std::uint64_t id) const
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        if (object->GetId() == id) return object;
    return nullptr;
}
void ObjectManager::Clear()
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        object->m_DestroyRequested = true;
    for (const std::shared_ptr<ObjectBase>& object : m_PendingObjects)
        object->m_DestroyRequested = true;
    m_Objects.clear();
    m_PendingObjects.clear();
}
void ObjectManager::ApplyPendingObjects()
{
    EndFrame();
    m_Objects.reserve(m_Objects.size() + m_PendingObjects.size());
    for (std::shared_ptr<ObjectBase>& object : m_PendingObjects)
        m_Objects.push_back(std::move(object));
    m_PendingObjects.clear();
}
void ObjectManager::Update(float gameDeltaTime, float realDeltaTime)
{
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        if (object->IsActive())
            object->UpdateFrame(gameDeltaTime, realDeltaTime);
}
void ObjectManager::Draw(RenderLayer layer, const Camera& camera)
{
    if (layer == RenderLayer::WorldTransparent || layer == RenderLayer::WorldOverlay)
    {
        // 半透明は深度を書かないため、カメラの視線方向で奥から手前へ描画する。
        std::vector<ObjectBase*> objects;
        for (const std::shared_ptr<ObjectBase>& object : m_Objects)
            if (object->IsActive() && object->GetRenderLayer() == layer)
                objects.push_back(object.get());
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
            if (object->IsActive())
                object->Draw();
        return;
    }
    // 通常の 3D と UI は追加順を維持する。UI は後の物件が上に重なる。
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        if (object->IsActive() && object->GetRenderLayer() == layer)
            object->Draw();
}
void ObjectManager::EndFrame()
{
    // Update と衝突通知が完了してから、管理側の共有所有権を解放する。
    const auto destroyed = [](const std::shared_ptr<ObjectBase>& object) { return object->IsDestroyRequested(); };
    std::erase_if(m_Objects, destroyed);
    std::erase_if(m_PendingObjects, destroyed);
}

void ObjectManager::DrawShadow()
{
    // 別の登録表を持たず、現在の世界に登録された物件を毎回走査する。
    for (const std::shared_ptr<ObjectBase>& object : m_Objects)
        if (object->IsActive() && object->GetRenderLayer() == RenderLayer::World3D && object->CastsShadow())
            object->DrawShadow();
}
