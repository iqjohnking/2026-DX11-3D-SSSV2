#pragma once

#include "Object/Terrain/StageTerrainBase.h"
#include "Graphics/Model/CylinderMesh.h"

/// 円形の上面・下面と側面を持つ直立円柱。一般の足場や柱として使う。
class StageCylinder final : public StageTerrainBase
{
public:
    StageCylinder(float radius, float height, const std::optional<PlatformAtlasSettings>& atlas = {});
    float GetHeight() const { return m_Height; }
    bool SetSize(float radius, float height, std::string& error, const std::optional<PlatformAtlasSettings>& atlas = {});

protected:
    const MeshBase& GetMesh() const override { return m_Mesh; }
    void UpdateCollision() override;
    void NormalizeTransform() override;
    bool IsYawOnly() const override { return true; }

private:
    CylinderMesh m_Mesh;
    float m_Radius;
    float m_Height;
    // 直立 Cylinder に合わせ、傾きと X・Z の異なる拡大率は制限する。
};
