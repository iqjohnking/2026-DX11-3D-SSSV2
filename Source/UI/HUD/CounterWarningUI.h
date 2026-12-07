#pragma once

#include <string>

#include "UI/Elements/SpriteUI.h"
#include "Object/Character/CounterWarningSettings.h"
#include "UI/HUD/GameUISettings.h"

class Camera;
class Renderer;

/// 攻撃の命中直前に出す十字の予告。形は共通で、種類（精密回避・弾き）ごとに色を変える。
class CounterWarningUI final
{
public:
    bool Initialize(const CounterWarningUISettings& settings, std::string& error);
    void SetSettings(const CounterWarningUISettings& settings) { m_Settings = settings; }
    void Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress,
        CounterWarningType type, float scale);

private:
    // 同じ画像を四方向に描き、中心から外へ伸ばす。
    SpriteUI m_Line;
    CounterWarningUISettings m_Settings;
};
