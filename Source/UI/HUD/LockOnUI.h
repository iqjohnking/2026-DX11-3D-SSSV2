#pragma once

#include "UI/HUD/GameUISettings.h"
#include "UI/Elements/SpriteUI.h"

class Camera;
class Renderer;

// ワールド上の目標を毎回投影し、距離で大きさが変わらない画面上の枠を描く。
class LockOnUI final
{
public:
    bool Initialize(const LockOnUISettings& settings, std::string& error);
    void Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float scale);

private:
    void DrawEdge(float left, float top, float width, float height);
    LockOnUISettings m_Settings;
    SpriteUI m_Frame;
};
