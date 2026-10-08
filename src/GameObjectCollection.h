#pragma once

#include <memory>
#include <span>
#include <vector>
#include "GameObjectBase.h"

class SceneBase;

// SceneBase ごとに物件を所有し、走査中の追加・削除を保留する。
class GameObjectCollection final
{
public:
    GameObjectCollection() = default;
    GameObjectCollection(const GameObjectCollection&) = delete;
    GameObjectCollection& operator=(const GameObjectCollection&) = delete;

    // 所有権を受け取り、次のフレーム開始時に有効化する。
    GameObjectBase& Add(std::unique_ptr<GameObjectBase> object);
    void Remove(GameObjectBase& object);
    std::span<const std::unique_ptr<GameObjectBase>> GetObjects() const { return m_Objects; }
    void Update(float deltaTime);
    void Draw();

private:
    friend class Game;
    void BeginFrame();
    void EndFrame();
    std::vector<std::unique_ptr<GameObjectBase>> m_Objects;
    std::vector<std::unique_ptr<GameObjectBase>> m_PendingObjects;
};
