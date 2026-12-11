#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Renderer;
class Texture;

/// 演出の showBanner が出す字卡を描く。経過時間は演出が持ち、ここは時刻から見た目を決めるだけ。
class BannerUI final
{
public:
    bool Initialize(const std::map<std::string, BannerUISettings>& settings, std::string& error);
    /// 名前が設定に無ければ何も描かない。
    void Draw(Renderer& renderer, std::string_view name, float elapsed, float scale);

private:
    struct Banner
    {
        BannerUISettings Settings;
        std::vector<std::shared_ptr<const Texture>> Letters;
    };
    void DrawRect(const std::shared_ptr<const Texture>& texture, float x, float y, float width, float height, const DirectX::SimpleMath::Color& color);

    std::map<std::string, Banner, std::less<>> m_Banners;
    std::shared_ptr<const Texture> m_White;
    SpriteUI m_Sprite;
};
