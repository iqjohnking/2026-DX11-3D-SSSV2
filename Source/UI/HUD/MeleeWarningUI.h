#pragma once

#include <string>

#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Camera;
class Renderer;

class MeleeWarningUI final
{
public:
    bool Initialize(std::string& error);
    void SetSettings(const MeleeWarningUISettings& settings) { m_Settings = settings; }
    void Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress, float scale);

private:
    // 同じ画像を四方向に描き、中心から外へ伸ばす。
    SpriteUI m_Line;
    MeleeWarningUISettings m_Settings;
};
