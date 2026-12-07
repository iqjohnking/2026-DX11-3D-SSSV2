#pragma once

#include <memory>
#include <span>
#include <string>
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
    enum class ReparentMode { KeepLocal, KeepWorld };
    bool SetTransformParent(ObjectBase& child, const std::shared_ptr<ObjectBase>& parent, ReparentMode mode);
#if defined(_DEBUG)
    struct TransformPlacement
    {
        ObjectBase* Object;
        std::shared_ptr<ObjectBase> Parent;
        Transform Local;
        bool IsPlacementEdit = true;
    };
    // 編集後の階層全体を検証してから、親とローカル姿勢をまとめて反映する。
    bool ApplyTransformPlacements(std::span<const TransformPlacement> placements, std::string& error);
    std::size_t GetPendingObjectCount() const { return m_PendingObjects.size(); }
    void CancelPendingObjectsFrom(std::size_t first);
    void SynchronizeTransforms();
#endif
    // 登録済みオブジェクトを Id で探す。削除後は nullptr。返すポインターは借用する。
    ObjectBase* FindObject(std::uint64_t id) const;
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
