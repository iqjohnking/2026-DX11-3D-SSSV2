#pragma once

#include <memory>
#include "Scene/SceneFlow/SceneFlowData.h"

class Renderer;
class GamepadIcons;
class SpriteUI;
struct UiTextData;

/// 場面ではなく、切り替え中だけ Game が更新・描画する画面。
class LoadingScreen final
{
public:
    LoadingScreen();
    ~LoadingScreen();
    bool Initialize(const SceneFlowData& data, std::string& error);
    void Restart();
    void Update(float deltaTime);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, const std::string& loadError);

private:
    std::unique_ptr<SpriteUI> m_Sprite;
    SceneFlowData m_Data;
};
