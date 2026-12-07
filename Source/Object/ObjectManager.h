#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>
#include "Object/ObjectBase.h"

class Camera;

/// Game が共有するオブジェクトを保持し、走査中の追加・削除を保留する。
class ObjectManager final
{
public:
    static std::shared_ptr<ObjectManager> GetInstance();
    ObjectManager(const ObjectManager&) = delete;
    ObjectManager& operator=(const ObjectManager&) = delete;

    /// オブジェクトを共有所有して登録待ちに入れる。登録は次の ApplyPendingObjects で行う。
    /// @param[in] object 登録するオブジェクト。管理側が shared_ptr を保持する。
    /// @return 渡したオブジェクトの参照。管理側が保持している間（削除要求後に取り除かれるまで）有効。
    /// @pre object が nullptr でなく、削除要求済みでなく、登録済み・登録待ちのどちらにもないこと。満たさなければ std::invalid_argument を投げる。
    /// @note Update・Draw の走査中や衝突の回呼の中から呼んでよい。登録待ちの間は Update・Draw・衝突判定・FindObject の対象外。
    /// @note 遊戯中は Game がヒットストップ以外のフレームの開始時に登録するので、フレーム中に追加した物体が動くのは次のフレームから。
    ObjectBase& Add(const std::shared_ptr<ObjectBase>& object);
    /// 削除要求済みの物体を取り除いてから、登録待ちを追加順に登録済みの末尾へ移す。
    /// @pre オブジェクトの走査（Update・Draw・衝突通知）やその回呼の中ではないこと。
    /// @note GetObjects() の span と、取り除いた物体への借用ポインターはここで無効になり得る。
    /// @note Game はヒットストップ以外のフレームの開始時に、SceneManager と SceneDefinitionApplier は初期化の区切りで呼ぶ。
    ///   登録待ちのまま削除要求された物体は、登録されずに捨てられる。
    void ApplyPendingObjects();
    /// 削除を要求する。直後から IsActive() は false になり、以後の Update・Draw・衝突判定から外れる。実体はまだ取り除かない。
    /// @param[in,out] object 登録済みまたは登録待ちのオブジェクト。どちらにもなければ何もしない。
    /// @note 走査中や衝突の回呼の中から呼んでよい。管理側は、衝突通知の後と描画の後の EndFrame、または次の ApplyPendingObjects で手放す。
    ///   その前に親子関係を外し、子はワールド姿勢を保つ。他に shared_ptr がなければ、ここで解放される。
    /// @note 取り消せない。削除要求済みの物体は Add し直せない。
    /// @note 取り除かれるまでは FindObject で見つかる。他の物体との接触は、次に行う衝突判定で相手側にだけ Exit が届く。
    void Remove(ObjectBase& object);
    enum class ReparentMode { KeepLocal, KeepWorld };
    /// 子に親を設定する。mode で現在のローカル姿勢とワールド姿勢のどちらを保つか選ぶ。
    bool SetTransformParent(ObjectBase& child, const std::shared_ptr<ObjectBase>& parent, ReparentMode mode);
#if defined(_DEBUG)
    struct TransformPlacement
    {
        ObjectBase* Object;
        std::shared_ptr<ObjectBase> Parent;
        Transform Local;
        bool IsPlacementEdit = true;
    };
    /// 編集後の階層全体を検証してから、親とローカル姿勢をまとめて反映する。
    bool ApplyTransformPlacements(std::span<const TransformPlacement> placements, std::string& error);
    std::size_t GetPendingObjectCount() const { return m_PendingObjects.size(); }
    void CancelPendingObjectsFrom(std::size_t first);
    /// 登録済みと登録待ちの有効な物体について、親から受け継いだ姿勢の変化を衝突形状などに反映する。
    void SynchronizeTransforms();
#endif
    /// 登録済みオブジェクトを ID で探し、借用ポインターを返す。
    /// @param id 探す物体の ObjectBase::GetId()。
    /// @return 見つかった物体。無効な物体や削除要求済みの物体も、取り除かれる前なら返すので、必要なら IsActive() を確かめる。
    /// @retval nullptr 該当なし。登録待ち（Add から ApplyPendingObjects まで）と、取り除かれた後の物体も nullptr。
    /// @note 返すポインターは所有権を持たない。EndFrame・ApplyPendingObjects で取り除かれ、他に shared_ptr がなければ解放されて無効になる。
    ///   フレームをまたいで保持せず、ID か weak_ptr を保存して使うたびに探し直す。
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
