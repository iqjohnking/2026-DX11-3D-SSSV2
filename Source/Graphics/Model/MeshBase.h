#pragma once

#include <array>
#include <vector>

#include "Graphics/Model/PlatformAtlasSettings.h"
#include "Graphics/Model/Vertex3D.h"

/// CPU 上の頂点・索引を保持する抽象基底。GPU 資源と描画は MeshRenderer が担当する。
class MeshBase
{
public:
    virtual ~MeshBase() = 0;
    const std::vector<Vertex3D>& GetVertices() const { return m_Vertices; }
    const std::vector<unsigned int>& GetIndices() const { return m_Indices; }

protected:
    /// UV は 2 ローカル単位で 1 回繰り返す。各面は外向きの順序で渡す。
    void AddQuad(const std::array<DirectX::SimpleMath::Vector3, 4>& points);
    void AddTriangle(
        const std::array<DirectX::SimpleMath::Vector3, 3>& points,
        const std::array<DirectX::SimpleMath::Vector2, 3>& uv);
    static bool IsPositiveDimension(float value);
    /// 平面の頂点範囲にアトラスを貼る。傾いた面や台形でも歪まないよう、面への投影で繰り返し座標を作る。
    void ApplyAtlas(std::size_t first, std::size_t count, const PlatformAtlasSettings& atlas);
    /// 頂点に選択範囲を持たせ、一回の繰り返しが占めるローカル寸法を返す。
    static DirectX::SimpleMath::Vector2 SetAtlasRegion(Vertex3D& vertex, const AtlasCellRect& rect, float unitsPerCell);
    void Clear() { m_Vertices.clear(); m_Indices.clear(); }
    std::vector<Vertex3D> m_Vertices;
    std::vector<unsigned int> m_Indices;
};

inline MeshBase::~MeshBase() = default;
