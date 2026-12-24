#pragma once

#include <string>

#include "UI/Elements/SpriteUI.h"

class Renderer;

/// 画面全体の背景。縦横比を保った画像を中央に置き、余った周囲を黒で埋める。
class BackgroundUI final
{
public:
    bool Initialize(const std::string& texturePath, std::string& error);
    /// 他の UI より奥に見せるため、最初に描く。
    void Draw(Renderer& renderer);

private:
    SpriteUI m_Sprite;
    float m_AspectRatio = 1.0f;
};
