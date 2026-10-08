#include "GameObjectCollection.h"

#include <algorithm>
#include <stdexcept>

GameObjectBase& GameObjectCollection::Add(std::unique_ptr<GameObjectBase> object)
{
    if (!object)
        throw std::invalid_argument("GameObjectCollection::Add requires an object");
    GameObjectBase& result = *object;
    m_PendingObjects.push_back(std::move(object));
    return result;
}
void GameObjectCollection::Remove(GameObjectBase& object)
{
    const auto owns = [&](const auto& objects)
    {
        return std::any_of(objects.begin(), objects.end(), [&](const auto& entry) { return entry.get() == &object; });
    };
    if (owns(m_Objects) || owns(m_PendingObjects))
        object.m_DestroyRequested = true;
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
void GameObjectCollection::Draw()
{
    for (const auto& object : m_Objects)
        if (object->IsActive())
            object->Draw();
}
void GameObjectCollection::EndFrame()
{
    // Update と衝突通知が完了するまで、物件のポインターを有効に保つ。
    const auto destroyed = [](const auto& object) { return object->IsDestroyRequested(); };
    std::erase_if(m_Objects, destroyed);
    std::erase_if(m_PendingObjects, destroyed);
}
