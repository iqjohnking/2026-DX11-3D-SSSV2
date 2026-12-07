#pragma once

#include <memory>
#include <string>
#include <d3d11.h>
#include <vector>
#include <wrl/client.h>
#include "Graphics/Model/Vertex3D.h"

class Shader;
class Texture;
class Renderer;

/// メニュー専用の三角形バッチ。UI の状態や設定値を持たない。
/// 色塊は単色の頂点(白いテクスチャ × 頂点色)として溜め、Draw で 1 回の描画呼び出しにまとめる。
class PauseMenuRenderer final
{
public:
    bool Initialize(std::string& error);
    void Begin();
    void AddRect(float left, float top, float width, float height, const DirectX::SimpleMath::Color& color);
    void AddQuad(const DirectX::SimpleMath::Vector2& a, const DirectX::SimpleMath::Vector2& b,
        const DirectX::SimpleMath::Vector2& c, const DirectX::SimpleMath::Vector2& d, const DirectX::SimpleMath::Color& color);
    void Draw(Renderer& renderer);
private:
    static constexpr std::size_t kVertexCapacity = 4096;
    void AddVertex(const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Color& color);
    std::vector<Vertex3D> m_Vertices;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Texture> m_Texture;
};
