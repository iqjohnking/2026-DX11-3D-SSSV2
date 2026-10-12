#include "GameObjectCollection.h"

#include <algorithm>
#include <stdexcept>
#include "Camera.h"

ObjectBase& GameObjectCollection::Add(std::unique_ptr<ObjectBase> object)
{
    if (!object)
        throw std::invalid_argument("GameObjectCollection::Add requires an object");
    ObjectBase& result = *object;
    m_PendingObjects.push_back(std::move(object));
    return result;
}
void GameObjectCollection::Remove(ObjectBase& object)
{
    const auto owns = [&](const auto& objects)
    {
        return std::any_of(objects.begin(), objects.end(), [&](const auto& entry) { return entry.get() == &object; });
    };
    if (owns(m_Objects) || owns(m_PendingObjects))
        object.m_DestroyRequested = true;
}
ObjectBase* GameObjectCollection::FindObject(std::uint64_t id) const
{
    for (const auto& object : m_Objects)
        if (object->GetId() == id) return object.get();
    return nullptr;
}
void GameObjectCollection::BeginFrame()
{
    EndFrame();
    m_Objects.reserve(m_Objects.size() + m_PendingObjects.size());
    for (auto& object : m_PendingObjects)
        m_Objects.push_back(std::move(object));
    m_PendingObjects.clear();
}
void GameObjectCollection::Update(float deltaTime)
{
    for (const auto& object : m_Objects)
        if (object->IsActive())
            object->Update(deltaTime);
}
void GameObjectCollection::Draw(RenderLayer layer, const Camera& camera)
{
    if (layer == RenderLayer::WorldTransparent)
    {
        // 半透明は深度を書かないため、カメラの視線方向で奥から手前へ描画する。
        std::vector<ObjectBase*> objects;
        for (const auto& object : m_Objects)
            if (object->IsActive() && object->GetRenderLayer() == layer)
                objects.push_back(object.get());
        const auto forward = camera.GetTarget() - camera.GetPosition();
        std::stable_sort(objects.begin(), objects.end(), [&](const auto* left, const auto* right)
        {
            return (left->GetTransform().GetPosition() - camera.GetPosition()).Dot(forward) >
                   (right->GetTransform().GetPosition() - camera.GetPosition()).Dot(forward);
        });
        for (auto* object : objects)
            if (object->IsActive())
                object->Draw();
        return;
    }
    // 通常の 3D と UI は追加順を維持する。UI は後の物件が上に重なる。
    for (const auto& object : m_Objects)
        if (object->IsActive() && object->GetRenderLayer() == layer)
            object->Draw();
}
void GameObjectCollection::EndFrame()
{
    // Update と衝突通知が完了するまで、物件のポインターを有効に保つ。
    const auto destroyed = [](const auto& object) { return object->IsDestroyRequested(); };
    std::erase_if(m_Objects, destroyed);
    std::erase_if(m_PendingObjects, destroyed);
}

void GameObjectCollection::DrawShadow()
{
    // 別の登録表を持たず、現在の場面に存在する物件を毎回走査する。
    for (const auto& object : m_Objects)
        if (object->IsActive() && object->GetRenderLayer() == RenderLayer::World3D && object->CastsShadow())
            object->DrawShadow();
}
