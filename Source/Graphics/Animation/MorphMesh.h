#pragma once

#include <span>
#include <string>
#include <vector>

#include "Graphics/Model/MeshRenderer.h"
#include "Graphics/Model/SkinnedModelData.h"

/// モーフの重みに合わせて頂点を動かしたメッシュ。骨による変形は、元のメッシュと同じく頂点シェーダーが行う。
class MorphMesh final
{
public:
    /// source は借用する。この MorphMesh より長く生存させる。
    /// isMouthShape は source の MorphTargets と同じ並びで、口の形だけを作るモーフなら true。
    /// 口の形を使っている間、口の頂点は他のモーフでは動かさない。
    bool Initialize(const SkinnedMeshData& source, std::vector<bool> isMouthShape, std::string& error);
    /// 頂点を作り直して GPU へ送る。重みが変わった時だけ呼ぶ。
    /// weights は source の MorphTargets と同じ並び。1 で素材の形になり、1 を超えるとさらに強く動く。
    /// 反映できなければ false。その間は元のメッシュを描く。
    bool Update(std::span<const float> weights);
    /// 変形したメッシュを借用で返す。重みが全て 0 なら nullptr で、元のメッシュをそのまま描けばよい。
    const MeshRenderer* GetRenderMesh() const
    {
        if (m_IsDeformed)
        {
            return &m_RenderMesh;
        }
        return nullptr;
    }

private:
    const SkinnedMeshData* m_Source = nullptr;
    MeshRenderer m_RenderMesh;
    std::vector<SkinnedVertex3D> m_OutputVertices;
    std::vector<bool> m_IsMouthShape;
    // 頂点ごと。口の形のモーフのどれかが動かす頂点なら true。
    std::vector<bool> m_IsMouthVertex;
    bool m_IsDeformed = false;
};
