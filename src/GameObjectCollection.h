#pragma once

#include <memory>
#include <span>
#include <vector>
#include "ObjectBase.h"

class SceneBase;
class Camera;

// SceneBase ごとに物件を所有し、走査中の追加・削除を保留する。
class GameObjectCollection final
{
public:
    GameObjectCollection() = default;
    GameObjectCollection(const GameObjectCollection&) = delete;
    GameObjectCollection& operator=(const GameObjectCollection&) = delete;

    // 所有権を受け取り、次のフレーム開始時に有効化する。
    ObjectBase& Add(std::unique_ptr<ObjectBase> object);
    void Remove(ObjectBase& object);
    // 登録済み物件を Id で探す。削除後は nullptr。返すポインターは借用する。
    ObjectBase* FindObject(std::uint64_t id) const;
    std::span<const std::unique_ptr<ObjectBase>> GetObjects() const { return m_Objects; }
    void Update(float deltaTime);
    void Draw(RenderLayer layer, const Camera& camera);
    void DrawShadow();

private:
    friend class Game;
    void BeginFrame();
    void EndFrame();

    // シーンに登録済みのオブジェクトを保持し、更新と描画に使用す
    std::vector<std::unique_ptr<ObjectBase>> m_Objects; 

    // 追加されたオブジェクトを一時保持し、安全なタイミングでObjectsへ移して初期化する。
    std::vector<std::unique_ptr<ObjectBase>> m_PendingObjects; 
};
