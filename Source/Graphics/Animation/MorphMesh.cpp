#include "Graphics/Animation/MorphMesh.h"

#include <algorithm>
#include <utility>

// ===== 準備 =====

bool MorphMesh::Initialize(const SkinnedMeshData& source, std::vector<bool> isMouthShape, std::string& error)
{
    if (isMouthShape.size() != source.MorphTargets.size())
    {
        error = "Morph mesh needs one mouth shape flag per morph target: " + source.Name;
        return false;
    }
    m_Source = &source;
    m_OutputVertices = source.Vertices;
    m_IsDeformed = false;
    m_IsMouthShape = std::move(isMouthShape);
    m_IsMouthVertex.assign(source.Vertices.size(), false);
    for (std::size_t i = 0; i < source.MorphTargets.size(); ++i)
    {
        if (!m_IsMouthShape[i])
        {
            continue;
        }
        for (const MorphVertexDelta& delta : source.MorphTargets[i].Vertices)
        {
            m_IsMouthVertex[delta.VertexIndex] = true;
        }
    }
    return m_RenderMesh.CreateDynamic(m_OutputVertices, source.Indices, error);
}

// ===== 毎フレーム =====

bool MorphMesh::Update(std::span<const float> weights)
{
    m_IsDeformed = false;
    if (!m_Source || weights.size() != m_Source->MorphTargets.size()) return false;

    const bool hasWeight = std::any_of(weights.begin(), weights.end(), [](float weight) { return weight != 0.0f; });
    if (!hasWeight) return true;

    // 口角を下げる表情と口を開く形を足すと口の形が崩れるため、口の形を使うほど他のモーフを口から外す。
    float mouthShapeWeight = 0.0f;
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        if (m_IsMouthShape[i])
        {
            mouthShapeWeight += weights[i];
        }
    }
    const float otherMouthScale = 1.0f - std::min(mouthShapeWeight, 1.0f);

    m_OutputVertices = m_Source->Vertices;
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        const float weight = weights[i];
        if (weight == 0.0f)
        {
            continue;
        }
        for (const MorphVertexDelta& delta : m_Source->MorphTargets[i].Vertices)
        {
            const bool isOverridden = m_IsMouthVertex[delta.VertexIndex] && !m_IsMouthShape[i];
            const float vertexWeight = isOverridden ? weight * otherMouthScale : weight;
            // 法線の長さは、骨で動かした後に頂点シェーダーが揃える。
            Vertex3D& output = m_OutputVertices[delta.VertexIndex].Vertex;
            output.Position += delta.Position * vertexWeight;
            output.Normal += delta.Normal * vertexWeight;
        }
    }
    m_IsDeformed = m_RenderMesh.UpdateVertices(m_OutputVertices);
    return m_IsDeformed;
}
