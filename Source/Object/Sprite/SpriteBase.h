#pragma once

#include <memory>
#include <string>

#include "Graphics/Sprites/Sprite.h"
#include "Object/ObjectBase.h"

/// 世界に置く画像の抽象基底。画像の見た目は Sprite が持つ。
/// Draw は派生クラスが実装し、描画する座標や向きに合わせた行列を作る。
class SpriteBase : public ObjectBase
{
public:
    bool Initialize(const std::string& texturePath, std::string& error);
    /// PS 未指定時は派生クラスの GetDefaultPixelShaderPath() を使う。
    /// Raw 画像には対応する PS を指定する。
    bool Initialize(const std::shared_ptr<const Texture>& texture, std::string& error,
        const std::string& pixelShaderPath = "");
    Sprite& GetSprite() { return m_Sprite; }

    void Update(float deltaTime) override;
    void Draw() override = 0;

protected:
    SpriteBase() = default;
    /// 空なら Sprite の既定を使う。HDR へ描く派生クラスはリニア出力の PS に置き換える。
    /// Initialize から呼ぶため、派生クラスの構築完了後に Initialize すること。
    virtual const char* GetDefaultPixelShaderPath() const { return ""; }
    void DrawQuad(const DirectX::SimpleMath::Matrix& world);

private:
    Sprite m_Sprite;
};
