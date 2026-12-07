#include "Object/Terrain/StageGround.h"

#include <cmath>
#include <utility>
#include <stb/stb_image.h>

#include "File/AssetPath.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

StageGround::StageGround(std::string heightmapPath)
    : StageTerrainBase(Color(0.8f, 0.8f, 0.8f, 1.0f)), m_HeightmapPath(std::move(heightmapPath))
{
    if (!m_HeightmapPath.empty()) RequireUprightTransform();
}

bool StageGround::SetSize(float width, float height, float depth, std::string& error)
{
    if (m_HeightmapPath.empty())
    {
        PlaneMesh mesh;
        if (!mesh.Create(width, depth))
        {
            error = "Ground size must be finite and positive.";
            return false;
        }
        if (!RebuildModel(mesh, error))
        {
            return false;
        }
        m_Mesh = std::move(mesh);
    }
    else
    {
        const auto isPositive = [](float value) { return std::isfinite(value) && value > 0.0f; };
        if (!isPositive(width) || !isPositive(height) || !isPositive(depth))
        {
            error = "Ground size must be finite and positive.";
            return false;
        }
        if (!m_HeightmapSamples && !LoadHeightmap(error))
        {
            return false;
        }
        std::shared_ptr<HeightfieldGrid> grid = std::make_shared<HeightfieldGrid>(*m_HeightmapSamples);
        grid->Width = width;
        grid->Depth = depth;
#if defined(_DEBUG)
        grid->HeightLimit = height;
#endif
        for (float& value : grid->Heights)
        {
            value *= height;
        }
        std::shared_ptr<HeightfieldMesh> mesh = std::make_shared<HeightfieldMesh>();
        if (!mesh->Create(*grid) || !RebuildModel(*mesh, error))
        {
            if (error.empty()) error = "Failed to build the heightfield mesh.";
            return false;
        }
        m_HeightfieldMesh = std::move(mesh);
        m_Grid = std::move(grid);
    }
    m_Width = width;
    m_Height = height;
    m_Depth = depth;
    UpdateCollision();
    return true;
}

// ===== 細部 =====

const MeshBase& StageGround::GetMesh() const
{
    if (m_HeightfieldMesh)
    {
        return *m_HeightfieldMesh;
    }
    return m_Mesh;
}

bool StageGround::LoadHeightmap(std::string& error)
{
    std::string path;
    if (!AssetPath::Resolve(m_HeightmapPath, path, error))
    {
        return false;
    }
    int width = 0, height = 0, channels = 0;
    // 8-bit の画像も 16-bit へ広げて読む。緩い起伏の段差を避けるため 16-bit を推奨する。
    stbi_us* pixels = stbi_load_16(path.c_str(), &width, &height, &channels, 1);
    if (!pixels)
    {
        error = "Failed to load heightmap: " + m_HeightmapPath;
        return false;
    }
    if (width < 2 || height < 2)
    {
        stbi_image_free(pixels);
        error = "Heightmap must be at least 2x2 pixels: " + m_HeightmapPath;
        return false;
    }
    std::shared_ptr<HeightfieldGrid> samples = std::make_shared<HeightfieldGrid>();
    samples->CountX = width;
    samples->CountZ = height;
    samples->Heights.resize(static_cast<std::size_t>(width) * height);
    for (int z = 0; z < height; ++z)
    {
        // 画像の上の行を +Z（奥）とし、上から見た地図と同じ向きにする。
        const int row = height - 1 - z;
        for (int x = 0; x < width; ++x)
        {
            samples->Heights[static_cast<std::size_t>(z) * width + x] =
                static_cast<float>(pixels[static_cast<std::size_t>(row) * width + x]) / 65535.0f;
        }
    }
    stbi_image_free(pixels);
    m_HeightmapSamples = std::move(samples);
    return true;
}

bool StageGround::ShareHeightfieldFrom(const StageGround& source, const Vector3& size)
{
    if (!source.m_Grid || m_HeightmapPath != source.m_HeightmapPath ||
        size.x != source.m_Width || size.y != source.m_Height || size.z != source.m_Depth)
    {
        return false;
    }
    m_HeightmapSamples = source.m_HeightmapSamples;
    m_HeightfieldMesh = source.m_HeightfieldMesh;
    m_Grid = source.m_Grid;
    m_Width = size.x;
    m_Height = size.y;
    m_Depth = size.z;
    ShareModelFrom(source);
    UpdateCollision();
    return true;
}

void StageGround::UpdateCollision()
{
    Collider* collider = GetTerrainCollider();
    if (!collider)
    {
        return;
    }
    const Matrix world = GetWorldMatrix();
    if (m_Grid)
    {
        collider->shape = ColliderShape::Heightfield;
        collider->heightfield.Grid = m_Grid;
        collider->heightfield.World = world;
        collider->heightfield.InverseWorld = world.Invert();
        return;
    }
    collider->shape = ColliderShape::Quad;
    // 描画した四隅から直接作り、有限の地面と衝突範囲を一致させる。
    for (size_t i = 0; i < collider->quad.Corners.size(); ++i)
    {
        collider->quad.Corners[i] = Vector3::Transform(m_Mesh.GetVertices()[i].Position, world);
    }
}
