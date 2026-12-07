#pragma once

#include <memory>
#include <span>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>
#include "Graphics/Model/Vertex3D.h"

class Shader;
class Texture;

/// 頂点配列内の独立した一本。画像は Draw の間だけ借用する。
struct TrailDrawRange
{
    std::size_t Start = 0;
    std::size_t Count = 0;
    const Texture* Image = nullptr;
    bool IsAdditive = false;
};

/// CPU で作られた三角帯を描く。軌跡の記録や寿命は扱わない。
class TrailRenderer final
{
public:
    bool Initialize(std::size_t capacity, const std::shared_ptr<const Shader>& shader, std::string& error);
    void Draw(std::span<const Vertex3D> vertices, std::span<const TrailDrawRange> ranges, const DirectX::SimpleMath::Matrix& world);
private:
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    std::size_t m_VertexCapacity = 0;
};
