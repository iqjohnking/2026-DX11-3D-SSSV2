#pragma once

#include <cmath>
#include "Camera/CameraInteractionSettings.h"
#include "Camera/GameplayCameraSettings.h"

/// 3D 画面でカメラと関わる物体だけが持つ、カメラ設定と、遮蔽による実行時の不透明度。
/// ObjectBase は持たない。UI・スプライト・軌跡のようにカメラと関わらない物体には不要なため、
/// 必要な物体が自分のメンバーとして持ち、ObjectBase::GetCameraInteractionState をオーバーライドして公開する。
class CameraInteractionState
{
public:
    CameraInteractionState() = default;
    explicit CameraInteractionState(const CameraInteractionSettings& settings) : m_Settings(settings) {}

    const CameraInteractionSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const CameraInteractionSettings& settings) { m_Settings = settings; }
    /// 遮蔽で淡化するときに使う見た目の分類。物体の種類から配置側が決める。
    CameraOcclusionGroup GetOcclusionGroup() const { return m_OcclusionGroup; }
    void SetOcclusionGroup(CameraOcclusionGroup group) { m_OcclusionGroup = group; }
    /// 遮蔽で変化する現在の不透明度。1 で不透明。描画時に距離フェードとは別に使う。
    float GetOpacity() const { return m_Opacity; }
    void ResetFade() { m_Opacity = 1.0f; }

    /// 遮っている間は targetOpacity へ、そうでなければ 1 へ、毎秒の率で近づける。
    void UpdateFade(bool isOccluding, float targetOpacity, float fadeRate, float restoreRate, float deltaTime)
    {
        const float target = isOccluding ? targetOpacity : 1.0f;
        if (m_Opacity == target) return;

        const float rate = isOccluding ? fadeRate : restoreRate;
        m_Opacity += (target - m_Opacity) * (1.0f - std::exp(-rate * deltaTime));
        constexpr float kOpacityEpsilon = 0.0001f;
        if (std::abs(target - m_Opacity) <= kOpacityEpsilon)
        {
            m_Opacity = target;
        }
    }

private:
    CameraInteractionSettings m_Settings;
    CameraOcclusionGroup m_OcclusionGroup = CameraOcclusionGroup::Terrain;
    float m_Opacity = 1.0f;
};
