#pragma once

#include <array>
#include <memory>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>
#include "Graphics/Model/Vertex3D.h"

class Shader;
class Texture;

/// スプライト一枚の GPU 資源と描画。アニメーションや表示条件は扱わない。
class SpriteRenderer final
{
public:
    bool Initialize(const std::shared_ptr<const Shader>& shader, std::string& error);
    void Draw(const Texture& texture, const std::array<Vertex3D, 4>& vertices,
        const DirectX::SimpleMath::Matrix& world);
private:
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
};
