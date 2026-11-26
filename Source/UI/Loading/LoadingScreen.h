#pragma once

#include <memory>
#include "Scene/Flow/SceneFlowData.h"

class Renderer;
class GamepadIcons;
class SpriteUI;

// 場面ではなく、切り替え中だけ Game が更新・描画する画面。
class LoadingScreen final
{
public:
    LoadingScreen();
    ~LoadingScreen();
    bool Initialize(const SceneFlowData& data, std::string& error);
    void Restart();
    void Update(float deltaTime);
    // returnPrompt は読み込み失敗時に、エラー文の下へ出すタイトルへ戻る操作案内。
    void Draw(Renderer& renderer, GamepadIcons& icons, const std::wstring& returnPrompt, const std::string& loadError);

private:
    std::unique_ptr<SpriteUI> m_Sprite;
    SceneFlowData m_Data;
};
