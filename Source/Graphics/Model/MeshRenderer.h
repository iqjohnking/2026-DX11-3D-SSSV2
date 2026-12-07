#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <string>
#include <vector>

#include "Graphics/Model/Vertex3D.h"
#include "Graphics/Model/SkinnedVertex3D.h"

/// 一つのメッシュの GPU バッファを所有し、頂点とインデックスを使って描画する。
/// 材質、画像、Shader、World 行列の設定は呼び出し側が担当する。
class MeshRenderer final
{
public:
    bool Create(
        const std::vector<Vertex3D>& vertices,
        const std::vector<unsigned int>& indices,
        std::string& error);
    bool Create(
        const std::vector<SkinnedVertex3D>& vertices,
        const std::vector<unsigned int>& indices,
        std::string& error);
    /// CPU で変形する頂点だけを更新可能にし、インデックスは固定する。
    bool CreateDynamic(
        const std::vector<SkinnedVertex3D>& vertices,
        const std::vector<unsigned int>& indices,
        std::string& error);
    bool UpdateVertices(const std::vector<SkinnedVertex3D>& vertices);
    void Draw() const;
    /// 材質とデバッグ法線を描かず、現在の Shader で幾何だけを提出する。
    void DrawGeometry() const;
    bool IsValid() const { return m_VertexBuffer && m_IndexBuffer && m_IndexCount != 0; }

private:
    bool CreateBuffers(
        const void* vertices,
        std::size_t vertexCount,
        UINT stride,
        const std::vector<unsigned int>& indices,
        std::string& error,
        bool isDynamic = false);
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_IndexBuffer;
    UINT m_IndexCount = 0;
    UINT m_VertexCount = 0;
    UINT m_VertexStride = sizeof(Vertex3D);
    bool m_IsDynamic = false;
};
