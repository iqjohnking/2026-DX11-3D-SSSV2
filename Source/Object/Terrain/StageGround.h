#pragma once

#include <memory>
#include <string>
#include "Object/Terrain/StageTerrainBase.h"
#include "Collision/HeightfieldCollider.h"
#include "Graphics/Model/HeightfieldMesh.h"
#include "Graphics/Model/PlaneMesh.h"

/// 高さマップがなければ、描画した四隅を使って有限の四角形の当たり判定を作る。
/// 高さマップがあれば、起伏のあるメッシュと Heightfield Collider を作る。
class StageGround final : public StageTerrainBase
{
public:
    /// 高さマップのパスを受け取る。空なら平面を使う。描画の初期化前に SetSize または ShareHeightfieldFrom で形状を用意する。
    explicit StageGround(std::string heightmapPath);
    float GetWidth() const { return m_Width; }
    float GetDepth() const { return m_Depth; }
    /// 幅・奥行きと高さの倍率を設定する。height は高さマップの画素値が 1.0 のときの高さで、平面では使わない。
    bool SetSize(float width, float height, float depth, std::string& error);
    /// 同じ高さマップと寸法の地面から、形状と描画モデルを共有する。呼び出し側で地面の色テクスチャも合わせる。
    bool ShareHeightfieldFrom(const StageGround& source, const DirectX::SimpleMath::Vector3& size);

protected:
    const MeshBase& GetMesh() const override;
    void UpdateCollision() override;
    /// 高さマップを使う地面は、衝突判定で高さを引けるように鉛直軸まわりの回転だけを使う。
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
