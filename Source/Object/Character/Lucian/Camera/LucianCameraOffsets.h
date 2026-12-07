#pragma once

#include <cstdint>
#include <vector>
#include <SimpleMath.h>

#include "Camera/GameplayCameraSettings.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"

/// Lucian がゲーム中のカメラへ渡すずらし。Camera: イベントの運鏡と、子機で上を向く時の支点の寄せを持つ。
/// どちらも値を作るだけで、カメラへの適用は GameplayCameraController が行う。更新の入口は二つで、呼ぶ時機は Lucian が決める。
class LucianCameraOffsets final
{
public:
    /// Action の終了で退出させる運鏡。ExceptRun は前方回避から走行へ渡す運鏡を残し、RunOnly はそれだけを退出させる。
    enum class ShotRelease { All, ExceptRun, RunOnly };

    /// そのフレームの最初の運鏡が、それまでの運鏡を置き換える。新しい運鏡は前の最大の重みを引き継ぎ、同じフレームに始まったものは足し合わせる。
    void StartShot(const LucianCameraShotSettings& shot, bool isHeldThroughRun = false);
    /// ゲーム時間で運鏡を進める。呼ぶたびにフレームを数え、経過時間が 0 でも同じフレームの開始要求を区切る。
    void UpdateShots(float deltaTime);
    /// 維持の残りを飛ばし、今の重みから退出を始める。
    void ReleaseShots(ShotRelease release);
    /// 働いている運鏡のずらしを重みで足し合わせたもの。
    CameraShotOffset GetShotOffset() const;

    /// 支点の寄せ量を targetBlend へ followSpeed（1/秒）でゆっくり近づけ、followOffset（主役から子機の追従位置まで）に掛ける。
    /// deltaTime が 0 なら寄せ量は変えず、新しい followOffset で支点だけを計算し直す。
    void UpdateDronePivot(const DirectX::SimpleMath::Vector3& followOffset, float targetBlend, float followSpeed, float deltaTime);
    DirectX::SimpleMath::Vector3 GetPivotOffset() const { return m_PivotOffset; }

private:
    // 再生中の運鏡（設定の写し）。区間は入る（維持を含む）か退出のどちらかで、経過秒はその区間の始めから数える。
    struct ActiveShot
    {
        LucianCameraShotSettings Settings;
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
    // 上を向くときにカメラの支点を子機へ寄せる量（0 から 1、ゆっくり追う）と、その結果のずらし。
    float m_DroneBlend = 0.0f;
    DirectX::SimpleMath::Vector3 m_PivotOffset = DirectX::SimpleMath::Vector3::Zero;
};
