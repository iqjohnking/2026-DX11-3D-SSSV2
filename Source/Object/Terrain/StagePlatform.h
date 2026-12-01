#pragma once

#include "Object/Terrain/StageTerrainBase.h"
#include "Graphics/Model/BoxMesh.h"

// 上面・下面・側面を持つ箱形地形。足場や壁として使う。
class StagePlatform final : public StageTerrainBase
{
public:
    StagePlatform(float width, float height, float depth, const std::optional<PlatformAtlasSettings>& atlas = {});
    float GetWidth() const { return m_Width; }
    float GetHeight() const { return m_Height; }
    float GetDepth() const { return m_Depth; }
    bool SetSize(const DirectX::SimpleMath::Vector3& size, std::string& error, const std::optional<PlatformAtlasSettings>& atlas = {});

protected:
    const MeshBase& GetMesh() const override { return m_Mesh; }
    void UpdateCollision() override;

private:
    BoxMesh m_Mesh;
    float m_Width;
    float m_Height;
    float m_Depth;
    // 最初の実装は Y 軸回転だけを許可し、上面を水平に保つ。
};
