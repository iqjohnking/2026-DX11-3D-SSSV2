#pragma once

#include <functional>
#include <memory>
#include <span>
#include "Graphics/Animation/AnimationClip.h"
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include "Graphics/Animation/Skeleton.h"

// 一体分の CPU 再生状態。共有モデルや GPU リソースには姿勢を書き込まない。
class Animator final
{
public:
    enum class BlendCurve { Linear, SmoothStep };
    bool Initialize(const Skeleton& skeleton);
    void Play(
        std::shared_ptr<const AnimationClip> clip,  // クリップ。 
        bool isLooping = true,                           // ループ再生するか。
        float speed = 1.0f,                         // 再生速度。
        float startNormalizedTime = 0.0f,           // 開始位置。0～1。
        std::span<const AnimationEventMarker> events = {}); // 空ならクリップのイベントを使う。

    // 混合設定を先に、切り替え先の再生設定を後に指定する。
    void BlendTo(
        std::shared_ptr<const AnimationClip> clip,  // 切り替え先のクリップ。
        float blendSeconds,                         // 混合にかける秒数。0 以下なら即時再生。
        bool isSourcePoseFrozen = false,              // 混合元を現在の姿勢に固定する。
        BlendCurve curve = BlendCurve::Linear,      // 混合率の変化。
        bool isLooping = true,                           // 切り替え先をループ再生するか。
        float speed = 1.0f,                         // 切り替え先の再生速度。
        float targetStartNormalizedTime = 0.0f,     // 切り替え先の開始位置。0～1。
        std::span<const AnimationEventMarker> events = {}); // 空ならクリップのイベントを使う。

    // 今回の正式再生の通過範囲。循環をまたぐ場合も Advance は折り返さない。
    struct PlaybackStep
    {
        double StartClipRatio = 0.0;
        double AdvanceClipRatio = 0.0;
        double RequestedClipAdvance = 0.0;
    };
    const PlaybackStep& GetPlaybackStep() const { return m_PlaybackStep; }
    void Update(float deltaTime);
    void SetPlaybackSettings(bool isLooping, float speed);
    // 非ループの目標だけを止める。1 は制限なし。現在位置は巻き戻さない。
    void SetHoldNormalizedTime(float normalizedTime);
    void RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    // 姿勢行列のみを補正する。ノード数は変更せず、補正後に描画・装備用行列を再構築する。
    void ModifyLocalPose(const std::function<void(
        const Skeleton&,
        std::vector<DirectX::SimpleMath::Matrix>&)>& modifier);
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return m_BoneMatrices; }
    // 装備の取り付けに使うモデル空間の姿勢。スキニング用 Offset は含めない。
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const;
    // 混合中は切り替え先の再生時間を返す。
    double GetTime() const { return m_Time; }
    float GetNormalizedTime() const;
    bool IsBlending() const { return m_BlendDuration > 0.0f; }
    float GetBlendProgress() const;
    float GetBlendWeight() const;
    bool IsPlaybackFinished() const;
    AnimationPlaybackId GetPlaybackId() const { return m_PlaybackId; }
    std::span<const AnimationPlaybackEvent> GetTriggeredEvents() const { return m_TriggeredEvents; }
private:
    void RebuildPoseMatrices();
    void BeginEventPlayback(std::span<const AnimationEventMarker> events);
    void CollectEvents(double advanceTicks);
    // 所有者はモデルの shared_ptr を Animator より長く保持する。
    const Skeleton* m_Skeleton = nullptr;
    std::shared_ptr<const AnimationClip> m_Clip;
    std::vector<DirectX::SimpleMath::Matrix> m_FallbackLocals, m_Locals, m_Globals, m_BoneMatrices;
    double m_Time = 0.0;
    PlaybackStep m_PlaybackStep;
    float m_Speed = 1.0f;
    float m_HoldNormalizedTime = 1.0f;
    bool m_IsLooping = true;
    AnimationPlaybackId m_PlaybackId = 0;
    std::vector<AnimationEventMarker> m_EventMarkers;
    std::vector<bool> m_EventFired;
    std::vector<AnimationPlaybackEvent> m_TriggeredEvents;
    bool m_IsStartEventsIncluded = false;
    bool m_IsFinishedEventSent = false;
    std::shared_ptr<const AnimationClip> m_SourceClip;
    std::vector<DirectX::SimpleMath::Matrix> m_SourceLocals;
    std::vector<DirectX::SimpleMath::Matrix> m_SourceModelPose;
    double m_SourceTime = 0.0;
    float m_SourceSpeed = 1.0f;
    bool m_IsSourceLooping = true;
    float m_BlendTime = 0.0f;
    float m_BlendDuration = 0.0f;
    BlendCurve m_BlendCurve = BlendCurve::Linear;
};
