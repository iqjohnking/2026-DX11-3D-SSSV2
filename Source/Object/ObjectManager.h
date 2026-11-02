#pragma once

#include <memory>
#include <span>
#include <vector>
#include "Object/ObjectBase.h"

class Camera;

// Game が共有するオブジェクトを保持し、走査中の追加・削除を保留する。
class ObjectManager final
{
public:
    static std::shared_ptr<ObjectManager> GetInstance();
    ObjectManager(const ObjectManager&) = delete;
    ObjectManager& operator=(const ObjectManager&) = delete;

    // 同じオブジェクトの共有所有権を保持し、次のフレーム開始時に登録する。
    ObjectBase& Add(const std::shared_ptr<ObjectBase>& object);
    // 初期化の区切り、またはフレーム開始時に呼ぶ。オブジェクトの走査・回呼中には呼ばない。
    void ApplyPendingObjects();
    void Remove(ObjectBase& object);
    // 登録済みオブジェクトを Id で探す。削除後は nullptr。返すポインターは借用する。
    ObjectBase* FindObject(std::uint64_t id) const;
    // 継続して観察する利用側は、この共有参照から weak_ptr を作る。
    std::shared_ptr<ObjectBase> FindSharedObject(std::uint64_t id) const;
    std::span<const std::shared_ptr<ObjectBase>> GetObjects() const { return m_Objects; }
    void Update(float gameDeltaTime, float realDeltaTime);
    void Draw(RenderLayer layer, const Camera& camera);
    void DrawShadow();

private:
    friend class Game;
    ObjectManager() = default;
    // Game が走査と通知の外で呼び、外部の共有参照が残るオブジェクトも無効にする。
    void Clear();
    void EndFrame();

    // 登録済みオブジェクトの共有所有権を保持し、更新と描画に使用する。
    std::vector<std::shared_ptr<ObjectBase>> m_Objects;

    // 追加されたオブジェクトを一時保持し、安全なタイミングで登録する。
    std::vector<std::shared_ptr<ObjectBase>> m_PendingObjects;
};
