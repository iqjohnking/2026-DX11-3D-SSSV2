#pragma once

#include "Object/Terrain/StageTerrainBase.h"
#include "Graphics/Model/PlaneMesh.h"

// 厚みを持たない矩形の地面。有限範囲の Quad Collider を使用する。
class StageGround final : public StageTerrainBase
{
public:
    StageGround(float width, float depth);
    float GetWidth() const { return m_Width; }
    float GetDepth() const { return m_Depth; }
    bool SetSize(float width, float depth, std::string& error);

protected:
    const MeshBase& GetMesh() const override { return m_Mesh; }
    void UpdateCollision() override;

private:
    PlaneMesh m_Mesh;
    // ローカル形状の寸法。描画と衝突の両方で同じ値を使う。
    float m_Width;
    float m_Depth;
};
