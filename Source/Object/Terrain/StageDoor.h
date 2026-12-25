#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "Graphics/Particles/ParticleEffect.h"
#include "Object/Terrain/StageDoorDefinition.h"
#include "Object/Terrain/StagePlatform.h"

/// 箱形の扉。開くと閉じた位置から下がり、閉じると元の位置へ上がる。描画と有効な当たり判定が一緒に動く。
class StageDoor final : public StagePlatform
{
public:
    using StagePlatform::StagePlatform;

    /// 失敗時の error は扉の設定の項目名から始まる。どの扉かは呼び出し側が前に付ける。
    static bool PreloadResources(const StageDoorDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    /// closedTransform は閉じた姿勢。失敗時の error は PreloadResources と同じ形にする。
    bool InitializeDoor(const StageDoorDefinition& definition, const Transform& closedTransform, std::string& error);
    /// 開き始める。もう開いているか、開いている途中なら何もしない。
    void Open();
    /// 閉じ始める。もう閉じているか、閉じている途中なら何もしない。
    void Close();
    void UpdateMovement(float deltaTime);
    /// 動いている途中の扉を、動き終えた姿勢にする。演出を飛ばした場合にも使う。
    void FinishMovement();
    bool IsOpen() const { return m_State == State::Open; }
    bool IsMoving() const { return m_State == State::Opening || m_State == State::Closing; }
    /// 閉じた姿勢を決め、今の開き具合の位置へ置く。
    void SetClosedTransform(const Transform& transform);
#if defined(_DEBUG)
    /// 編集で作り直した扉に、遊びの中で開閉した結果を引き継ぐ。まだ動いていなければ、新しい設定の初めの状態のままにする。
    void InheritMovement(const StageDoor& previous);
    Transform GetEditedLocalTransform(const Transform& closedTransform) const;
#endif

private:
    enum class State { Closed, Opening, Open, Closing };
    void OnTransformParentChanged(const Transform& oldParentWorld, const Transform& newParentWorld) override;
    void StartMovement(State state);
    void Place(float progress);
    Transform GetOpeningTransform(const Transform& closedTransform, float progress) const;

    StageDoorDefinition m_Definition;
    std::vector<std::unique_ptr<ParticleEffect>> m_SmokeEffects;
    Transform m_ClosedTransform;
    // 閉じた姿勢から開いた秒数。閉じる時は減っていく。
    float m_Elapsed = 0.0f;
    State m_State = State::Closed;
};
