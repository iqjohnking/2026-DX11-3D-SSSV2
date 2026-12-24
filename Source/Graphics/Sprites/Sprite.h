#pragma once

#include <array>
#include <memory>
#include <string>

#include "Graphics/Sprites/Animation2D.h"
#include "Graphics/Sprites/SpriteRenderer.h"

class Texture;

/// 一枚の画像の見た目（画像、大きさ、色、UV、スプライトシートのコマ）と描画。
/// 置く場所は持たない。画面に置くなら SpriteUI、世界に置くなら SpriteBase を使う。
class Sprite
{
public:
    /// PS 未指定時は、ColorSRGB 画像を表示色で出力する PS を使う。
    /// Raw 画像や HDR へ描く場合は対応する PS を指定する。
    bool Initialize(const std::string& texturePath, std::string& error);
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error,
        const std::string& pixelShaderPath = "");
    void SetTexture(const std::shared_ptr<const Texture>& texture) { m_Texture = texture; }
    bool SetSize(const DirectX::SimpleMath::Vector2& size);
    /// UV は 0～1。指定した範囲の中を Animation2D がさらに分割する。
    bool SetUV(const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size);
    /// 各コマの四辺から除く余白をテクスチャのピクセル単位で指定する。描画時に各辺の幅の半分未満に収める。
    bool SetFramePaddingPixels(int pixels);
    /// 0,0 は左上、0.5,0.5 は中心。置く位置にこの点を合わせる。
    bool SetPivot(const DirectX::SimpleMath::Vector2& pivot);
    /// 頂点色の RGB にリニア値、Alpha に不透明度を指定する。各成分は 0～1。
    bool SetColor(const DirectX::SimpleMath::Color& color);
    /// 専用の PS へ渡す二つの値。PS では TEXCOORD1 で受け取る。既定の PS は使わない。
    void SetShaderParameters(const DirectX::SimpleMath::Vector2& parameters) { m_ShaderParameters = parameters; }
    void SetVisible(bool isVisible) { m_IsVisible = isVisible; }
    Animation2D& GetAnimation2D() { return m_Animation2D; }

    void Update(float deltaTime) { m_Animation2D.Update(deltaTime); }
    void DrawQuad(const DirectX::SimpleMath::Matrix& world);

private:
    std::shared_ptr<const Texture> m_Texture;
    std::array<Vertex3D, 4> m_Vertices{};
    SpriteRenderer m_Renderer;
    // 初期サイズは 1×1。UI はピクセル、世界に置く画像はワールド単位で指定する。
    DirectX::SimpleMath::Vector2 m_Size{1.0f, 1.0f};
    DirectX::SimpleMath::Vector2 m_UvPosition{0.0f, 0.0f};
    DirectX::SimpleMath::Vector2 m_UvSize{1.0f, 1.0f};
    DirectX::SimpleMath::Vector2 m_Pivot{0.5f, 0.5f};
    DirectX::SimpleMath::Color m_Color{1.0f, 1.0f, 1.0f, 1.0f};
    DirectX::SimpleMath::Vector2 m_ShaderParameters{0.0f, 0.0f};
    Animation2D m_Animation2D;
    int m_FramePaddingPixels = 0;
    bool m_IsVisible = true;
};
