#pragma once

#include <array>
#include <memory>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>

#include "Object/ObjectBase.h"
#include "Object/Sprite/Animation2D.h"
#include "Graphics/Model/Vertex3D.h"

class Texture;
class Shader;

// 画像、見た目、スプライトシートアニメーションを共用する抽象基底。
// 座標系、投影、カメラへの向きは派生クラスが決める。
class SpriteBase : public ObjectBase
{
public:
    bool Initialize(const std::string& texturePath, std::string& error);
    // PS 未指定時は派生クラスの GetDefaultPixelShaderPath() を使う。
    // Raw 画像には対応する PS を指定する。
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error,
        const std::string& pixelShaderPath = "");
    void SetTexture(const std::shared_ptr<const Texture>& texture) { m_Texture = texture; }
    bool SetSize(const DirectX::SimpleMath::Vector2& size);
    // UV は 0～1。指定した範囲の中を Animation2D がさらに分割する。
    bool SetUV(const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size);
    // 各コマの外周にある留め白を、画像全体のピクセル数で指定する。
    bool SetFramePaddingPixels(int pixels);
    // 0,0 は左上、0.5,0.5 は中心。Transform の位置にこの点を合わせる。
    bool SetPivot(const DirectX::SimpleMath::Vector2& pivot);
    // RGB はリニア値、Alpha は不透明度。
    bool SetColor(const DirectX::SimpleMath::Color& color);
    void SetFlipX(bool isFlip) { m_IsFlippedX = isFlip; }
    void SetFlipY(bool isFlip) { m_IsFlippedY = isFlip; }
    void SetVisible(bool isVisible) { m_IsVisible = isVisible; }
    const DirectX::SimpleMath::Vector2& GetSize() const { return m_Size; }
    Animation2D& GetAnimation2D() { return m_Animation2D; }
    const Animation2D& GetAnimation2D() const { return m_Animation2D; }

    void Update(float deltaTime) override;
    void Draw() override = 0;

protected:
    SpriteBase() = default;
    // 既定 PS は ColorSRGB 画像を表示色で出力する。HDR へ描く派生クラスはリニア出力の PS に置き換える。
    // Initialize から呼ぶため、派生クラスの構築完了後に Initialize すること。
    virtual const char* GetDefaultPixelShaderPath() const { return "shader/SpritePS.cso"; }
    void DrawQuad(const DirectX::SimpleMath::Matrix& world);

private:
    std::shared_ptr<const Texture> m_Texture;
    std::shared_ptr<const Shader> m_Shader;
    std::array<Vertex3D, 4> m_Vertices{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    // 初期サイズは 1×1。UI はピクセル、Billboard はワールド単位で指定する。
    DirectX::SimpleMath::Vector2 m_Size{1.0f, 1.0f};
    DirectX::SimpleMath::Vector2 m_UvPosition{0.0f, 0.0f};
    DirectX::SimpleMath::Vector2 m_UvSize{1.0f, 1.0f};
    DirectX::SimpleMath::Vector2 m_Pivot{0.5f, 0.5f};
    DirectX::SimpleMath::Color m_Color{1.0f, 1.0f, 1.0f, 1.0f};
    Animation2D m_Animation2D;
    int m_FramePaddingPixels = 0;
    bool m_IsFlippedX = false;
    bool m_IsFlippedY = false;
    bool m_IsVisible = true;
};
