#pragma once

#include <string>

#include "UI/Elements/SpriteUI.h"
#include "Object/Character/AttackWarningSettings.h"
#include "UI/HUD/GameUISettings.h"

class Camera;
class Renderer;

/// 攻撃の命中直前に出す十字の攻撃予告。形は共通で、種類（ジャスト回避・ジャストパリィ）ごとに色を変える。
class AttackWarningUI final
{
public:
    bool Initialize(const AttackWarningUISettings& settings, std::string& error);
    void SetSettings(const AttackWarningUISettings& settings) { m_Settings = settings; }
    void Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress,
        AttackWarningType type, float scale);

private:
    // 同じ画像を四方向に描き、中心から外へ伸ばす。
    SpriteUI m_Line;
    AttackWarningUISettings m_Settings;
};
