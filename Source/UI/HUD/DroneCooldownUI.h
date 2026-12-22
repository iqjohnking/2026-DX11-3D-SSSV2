#pragma once

#include <string>

#include "UI/Elements/RingGaugeUI.h"
#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Camera;
class Renderer;

/// 子機のそばに出す、特殊射撃の再使用待ち。輪が残りの割合だけ残り、中央の数字が 0 へ減っていく。
class DroneCooldownUI final
{
public:
    bool Initialize(const DroneCooldownUISettings& settings, std::string& error);
    /// dronePosition はワールド座標。remainingRatio は 1 で始まり 0 で終わる。画面の外なら描かない。
    void Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& dronePosition,
        float remainingSeconds, float remainingRatio, float scale);

private:
    DroneCooldownUISettings m_Settings;
    SpriteUI m_Dial;
    RingGaugeUI m_Ring;
};
