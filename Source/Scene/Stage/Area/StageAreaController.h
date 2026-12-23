#pragma once

#include <optional>
#include "Scene/Definition/SceneDefinition.h"

/// 選択した Area を適用するための移動、カメラ、光源、天気の設定。
struct StageAreaSelection
{
    AreaMovementSettings MovementSettings;
    /// 戻り値の参照先はステージデータ。受け手は設定値をコピーし、ポインタを保持しない。
    const AreaCameraSettings* CameraSettings = nullptr;
    AreaLightingSettings LightingSettings;
    float LightingBlendSeconds = 0.0f;
    AreaEnvironmentSettings Environment;
    float EnvironmentBlendSeconds = 0.0f;
    StageWeather Weather = StageWeather::None;
};

/// 位置と定義だけから設定を選ぶ。オブジェクト、Manager、Scene は参照しない。
class StageAreaController final
{
public:
    /// プレイヤーのワールド位置から Area を選ぶ。選択が変わらなければ空を返す。
    std::optional<StageAreaSelection> Update(
        const DirectX::SimpleMath::Vector3& playerPosition,
        const SceneDefinition& definition,
        bool isGrounded = true);
    void Reset();
#if defined(_DEBUG)
    void Refresh(const SceneDefinition& definition);
#endif
    std::optional<std::size_t> GetCurrentAreaIndex() const { return m_CurrentAreaIndex; }

private:
    std::optional<std::size_t> m_CurrentAreaIndex;
    bool m_IsAreaSelected = false;
#if defined(_DEBUG)
    std::string m_SelectedAreaId;
#endif
};
