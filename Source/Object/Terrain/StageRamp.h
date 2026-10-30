#pragma once

#include "Object/Terrain/StageTerrainBase.h"
#include "Graphics/Model/RampMesh.h"

// 平らな頂部と斜面を持つ地形。頂部の長さと位置で断面形状を決める。
class StageRamp final : public StageTerrainBase
{
public:
    // topPosition は 0～1。0 は底面の一端、1 は反対側の端へ頂部を寄せる。
    StageRamp(float width, float height, float bottomLength, float topLength, float topPosition);
    float GetWidth() const { return m_Width; }
    float GetHeight() const { return m_Height; }
    bool SetSize(float width, float height, float bottomLength, float topLength, float topPosition,
                 std::string& error);
    float GetBottomLength() const { return m_BottomLength; }
    float GetTopLength() const { return m_TopLength; }
    float GetTopPosition() const { return m_TopPosition; }

protected:
    const MeshBase& GetMesh() const override { return m_Mesh; }
    void UpdateCollision() override;

private:
    RampMesh m_Mesh;
    float m_Width;
    float m_Height;
    float m_BottomLength;
    float m_TopLength;
    float m_TopPosition;
    // Yaw は Transform を使い、別の回転値を保持しない。
};
