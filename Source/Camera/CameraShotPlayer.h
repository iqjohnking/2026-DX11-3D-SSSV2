#pragma once

class CharacterBase;
class Camera;
class PlayableCharacterBase;

#include <optional>

#include <cstdint>
#include <vector>

#include "Camera/GameplayCameraSettings.h"

/// 動作が始めた運鏡を重ねて再生し、ゲームプレイ用カメラへ足す量を作る。CameraManager が所有する。
class CameraShotPlayer final
{
public:
    /// Action の終了で退出させる運鏡。ExceptRun は前方ダッシュから走行へ渡す運鏡を残し、RunOnly はそれだけを退出させる。
    enum class ShotRelease { All, ExceptRun, RunOnly };

    /// そのフレームの最初の運鏡が、それまでの運鏡を置き換える。新しい運鏡は前の最大の重みを引き継ぎ、同じフレームに始まったものは足し合わせる。
    void StartShot(const CameraShotSettings& shot, const Camera& camera, const PlayableCharacterBase* player,
        bool isHeldThroughRun = false, const CharacterBase* owner = nullptr,
        std::optional<DirectX::SimpleMath::Vector3> focusTarget = std::nullopt);
    /// 運鏡ごとにゲーム時間か実時間で進める。呼ぶたびにフレームを数え、経過時間が 0 でも同じフレームの開始要求を区切る。
    void UpdateShots(float gameDeltaTime, float realDeltaTime);
    /// 維持の残りを飛ばし、今の重みから退出を始める。
    void ReleaseShots(ShotRelease release, const CharacterBase* owner = nullptr);
    /// 主役から相手への向きに視点を固定する運鏡が、まだ退出を始めていないか。
    bool IsFacingTarget() const;
    /// 働いている運鏡のずらしを重みで足し合わせたもの。
    CameraShotOffset GetShotOffset() const;
    /// 操作の基準に影響させない傾き、ズーム、注視点の補正を描画用のコピーへ加える。
    bool ApplyCharacterRelative(Camera& camera, const DirectX::SimpleMath::Vector3& origin) const;
    void ApplyRenderOffsets(Camera& camera, const PlayableCharacterBase& player) const;

private:
    // 再生中の運鏡（設定の写し）。区間は入る（維持を含む）か退出のどちらかで、経過秒はその区間の始めから数える。
    struct ActiveShot
    {
        CameraShotSettings Settings;
        const CharacterBase* Owner = nullptr;
        std::optional<DirectX::SimpleMath::Vector3> FocusTarget;
        DirectX::SimpleMath::Vector3 HorizontalForward{};
        DirectX::SimpleMath::Vector3 AxisLookOffset{};
        bool HasTargetAxis = false;
        bool IsHeldThroughRun = false;
        bool IsReleased = false;
        float Seconds = 0.0f;
        float StartWeight = 0.0f;
        float Weight = 0.0f;
    };
    std::vector<ActiveShot> m_Shots;
    // 運鏡を始めた最後のフレーム番号と、そのとき置き換えた運鏡から引き継いだ重み。
    std::uint64_t m_ShotFrame = 0;
    std::uint64_t m_Frame = 0;
    float m_ShotCarryWeight = 0.0f;
};
