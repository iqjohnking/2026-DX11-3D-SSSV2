#pragma once

#include <memory>
#include <string>
#include "Object/Terrain/StageTerrainBase.h"
#include "Collision/HeightfieldCollider.h"
#include "Graphics/Model/HeightfieldMesh.h"
#include "Graphics/Model/PlaneMesh.h"

// 地面。高度図がなければ厚みを持たない矩形で有限範囲の Quad Collider、
// あれば高度図の起伏を持つ網格で Heightfield Collider を使用する。
class StageGround final : public StageTerrainBase
{
public:
    // 寸法は SetSize で決める。Initialize より前に必ず呼ぶ。
    explicit StageGround(std::string heightmapPath);
    float GetWidth() const { return m_Width; }
    float GetDepth() const { return m_Depth; }
    // height は高度図の最大の高さ（画素値 1.0 の高さ）。高度図がなければ使わない。
    bool SetSize(float width, float height, float depth, std::string& error);
    // 同じ高度図・寸法・色テクスチャで初期化する場合に使う。
    bool ShareHeightfieldFrom(const StageGround& source, const DirectX::SimpleMath::Vector3& size);

protected:
    const MeshBase& GetMesh() const override;
    void UpdateCollision() override;
    // 高度図の衝突は、ローカルの真上がワールドの真上である前提で高さを引く。
    bool IsYawOnly() const override { return !m_HeightmapPath.empty(); }

private:
    bool LoadHeightmap(std::string& error);
    std::string m_HeightmapPath;
    // 読み込んだ画素値（0〜1）。Width/Depth は使わず、寸法の変更ではここから作り直す。
    std::shared_ptr<const HeightfieldGrid> m_HeightmapSamples;
    PlaneMesh m_Mesh;
    std::shared_ptr<const HeightfieldMesh> m_HeightfieldMesh;
    std::shared_ptr<const HeightfieldGrid> m_Grid;
    // ローカル形状の寸法。描画と衝突の両方で同じ値を使う。
    float m_Width = 1.0f;
    float m_Height = 0.0f;
    float m_Depth = 1.0f;
};
