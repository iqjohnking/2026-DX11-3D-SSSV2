#pragma once

#include <optional>
#include "Scene/Definition/SceneDefinition.h"

struct StageAreaSelection
{
    AreaMovementSettings MovementSettings;
    // 戻り値の参照先はステージデータ。受け手は設定値をコピーし、ポインタを保持しない。
    const AreaCameraSettings* CameraSettings = nullptr;
    // 関卡の霧で埋めた光源と、そこへ移る漸変秒数。
    AreaLightingSettings LightingSettings;
    float LightingBlendSeconds = 0.0f;
    StageWeather Weather = StageWeather::None;
};

// 位置と定義だけから設定を選ぶ。オブジェクト、Manager、Scene は参照しない。
class StageAreaController final
{
public:
    std::optional<StageAreaSelection> Update(
        const DirectX::SimpleMath::Vector3& playerPosition,
        const SceneDefinition& definition);
    void Reset();
    std::optional<std::size_t> GetCurrentAreaIndex() const { return m_CurrentAreaIndex; }

private:
    std::optional<std::size_t> m_CurrentAreaIndex;
    bool m_IsAreaSelected = false;
};
