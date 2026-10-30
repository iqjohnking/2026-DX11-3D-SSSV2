#pragma once

#include "UI/HUD/GameUISettings.h"

class Renderer;

// 受け取った現在 HP と最大 HP を表示する。キャラクターは保持しない。
class HealthUI final
{
public:
    void Initialize(const HealthUISettings& settings);
    bool Draw(Renderer& renderer, int health, int maxHealth, float scale);

private:
    HealthUISettings m_Settings;
};
