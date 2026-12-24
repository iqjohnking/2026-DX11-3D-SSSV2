#include "Scene/Stage/StageMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

#include <Windows.h>

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/Vertex3D.h"

#include "Object/ObjectManager.h"
#include "Object/Terrain/StageBoundaryWall.h"
#include "Object/Terrain/StageBuilding.h"
#include "Object/Terrain/StageDoor.h"
#include "Object/Terrain/StageGround.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 1 メートルを描く画素数。
    constexpr float kPixelsPerMeter = 6.0f;
    // 床の上限からこの高さより上にある物は、下を通れる屋根や梁とみなして描かない。
    constexpr float kHeadClearance = 2.2f;

    /// 画素の塗り分け。StageMapPS.hlsl が、画素の高さと FloorRange を比べて使う。
    struct Paint
    {
        // R は範囲内の高さで歩ける、G は範囲より高ければ壁、B は砂地。
        Color Marks;
        Vector2 FloorRange;
    };

    /// 描く範囲。ワールドの XZ で、Vector2 の y はワールドの Z。
    struct MapRange
    {
        Vector2 Min;
        Vector2 Max;
    };

    struct MapMesh
    {
        std::vector<Vertex3D> Vertices;
        std::vector<std::uint32_t> Indices;

        void AddVertex(const Vector3& position, const Paint& paint)
        {
            Vertex3D vertex{};
            vertex.Position = position;
            vertex.Color = paint.Marks;
            vertex.Uv = {position.y, 0.0f};
            vertex.Uv1 = paint.FloorRange;
            Vertices.push_back(vertex);
        }
    };

    /// 真上から見て点を全て囲む範囲。
    MapRange GetRange(std::span<const Vector3> points)
    {
        constexpr float kInfinity = std::numeric_limits<float>::infinity();
        MapRange range{{kInfinity, kInfinity}, {-kInfinity, -kInfinity}};
        for (const Vector3& point : points)
        {
            range.Min = Vector2::Min(range.Min, {point.x, point.z});
            range.Max = Vector2::Max(range.Max, {point.x, point.z});
        }
        return range;
    }

    bool IsOverlapping(const MapRange& a, const MapRange& b)
    {
        return a.Min.x < b.Max.x && a.Max.x > b.Min.x && a.Min.y < b.Max.y && a.Max.y > b.Min.y;
    }

    /// 頂点の並びは GetCornersOBB と同じ（添字の 1 が X、2 が Y、4 が Z の正の側）。
    void AddBox(MapMesh& mesh, std::span<const Vector3> corners, const Paint& paint)
    {
        constexpr std::uint32_t kFaces[6][4] =
        {
            {0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5},
        };
        const std::uint32_t first = static_cast<std::uint32_t>(mesh.Vertices.size());
        for (const Vector3& corner : corners)
        {
            mesh.AddVertex(corner, paint);
        }
        for (const std::uint32_t (&face)[4] : kFaces)
        {
            for (const std::uint32_t corner : {face[0], face[1], face[2], face[0], face[2], face[3]})
            {
                mesh.Indices.push_back(first + corner);
            }
        }
    }

    /// 真上から見えるのは上面だけなので、円盤で描く。
    void AddCylinder(MapMesh& mesh, const BoundingCylinder& cylinder, const Paint& paint)
    {
        constexpr std::uint32_t kSegments = 24;
        const std::uint32_t center = static_cast<std::uint32_t>(mesh.Vertices.size());
        const Vector3 top = cylinder.Center + Vector3(0.0f, cylinder.Height * 0.5f, 0.0f);
        mesh.AddVertex(top, paint);
        for (std::uint32_t i = 0; i < kSegments; ++i)
        {
            const float angle = DirectX::XM_2PI * static_cast<float>(i) / static_cast<float>(kSegments);
            mesh.AddVertex(top + Vector3(std::cos(angle), 0.0f, std::sin(angle)) * cylinder.Radius, paint);
            mesh.Indices.insert(mesh.Indices.end(), {center, center + 1 + i, center + 1 + (i + 1) % kSegments});
        }
    }

    /// 起伏のある地面のうち、描く範囲に入るマスだけを加える。
    void AddHeightfield(MapMesh& mesh, const HeightfieldCollider& field, const MapRange& range, const Paint& paint)
    {
        const HeightfieldGrid& grid = *field.Grid;
        // 地面の向きが回っていても取りこぼさないよう、範囲の四隅を地面の座標へ移して囲み直す。
        const Vector3 corners[] =
        {
            Vector3::Transform({range.Min.x, 0.0f, range.Min.y}, field.InverseWorld),
            Vector3::Transform({range.Max.x, 0.0f, range.Min.y}, field.InverseWorld),
            Vector3::Transform({range.Min.x, 0.0f, range.Max.y}, field.InverseWorld),
            Vector3::Transform({range.Max.x, 0.0f, range.Max.y}, field.InverseWorld),
        };
        const auto [min, max] = GetRange(corners);
        const auto toPoint = [](float position, float length, float cell, int count, bool isUpper)
        {
            const float index = (position + length * 0.5f) / cell;
            return std::clamp(static_cast<int>(isUpper ? std::ceil(index) : std::floor(index)), 0, count - 1);
        };
        const int startX = toPoint(min.x, grid.Width, grid.GetCellX(), grid.CountX, false);
        const int endX = toPoint(max.x, grid.Width, grid.GetCellX(), grid.CountX, true);
        const int startZ = toPoint(min.y, grid.Depth, grid.GetCellZ(), grid.CountZ, false);
        const int endZ = toPoint(max.y, grid.Depth, grid.GetCellZ(), grid.CountZ, true);
        if (startX >= endX || startZ >= endZ) return;

        const std::uint32_t first = static_cast<std::uint32_t>(mesh.Vertices.size());
        const std::uint32_t stride = static_cast<std::uint32_t>(endX - startX + 1);
        for (int z = startZ; z <= endZ; ++z)
        {
            for (int x = startX; x <= endX; ++x)
            {
                mesh.AddVertex(Vector3::Transform(grid.GetPoint(x, z), field.World), paint);
            }
        }
        for (int z = 0; z < endZ - startZ; ++z)
        {
            for (int x = 0; x < endX - startX; ++x)
            {
                const std::uint32_t corner = first + static_cast<std::uint32_t>(z) * stride + static_cast<std::uint32_t>(x);
                mesh.Indices.insert(mesh.Indices.end(),
                    {corner, corner + stride, corner + stride + 1, corner, corner + stride + 1, corner + 1});
            }
        }
    }

    /// 底が maxBottom より高い物は、下を通れるので加えない。
    void AddCollider(MapMesh& mesh, const Collider& collider, const MapRange& range, float maxBottom, const Paint& paint)
    {
        std::vector<Vector3> points;
        switch (collider.shape)
        {
        case ColliderShape::Heightfield:
            if (collider.heightfield.Grid)
            {
                AddHeightfield(mesh, collider.heightfield, range, paint);
            }
            return;
        case ColliderShape::Quad:
        {
            const std::uint32_t first = static_cast<std::uint32_t>(mesh.Vertices.size());
            for (const Vector3& corner : collider.quad.Corners)
            {
                mesh.AddVertex(corner, paint);
            }
            mesh.Indices.insert(mesh.Indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            return;
        }
        case ColliderShape::OBB:
            points = GetCornersOBB(collider.obb);
            break;
        case ColliderShape::Ramp:
        {
            // 斜面は底面を一周、上面を一周の順に並ぶので、箱の並びへそろえる。
            constexpr std::size_t kBoxOrder[RampCollider::VertexCount] = {0, 1, 4, 5, 3, 2, 7, 6};
            for (const std::size_t index : kBoxOrder)
            {
                points.push_back(collider.ramp.Vertices[index]);
            }
            break;
        }
        case ColliderShape::Cylinder:
        {
            const BoundingCylinder& cylinder = collider.cylinder;
            const Vector3 extent(cylinder.Radius, cylinder.Height * 0.5f, cylinder.Radius);
            points = {cylinder.Center - extent, cylinder.Center + extent};
            break;
        }
        default:
            return;
        }
        const float bottom = std::ranges::min(points, {}, &Vector3::y).y;
        if (bottom > maxBottom || !IsOverlapping(GetRange(points), range)) return;

        if (collider.shape == ColliderShape::Cylinder)
        {
            AddCylinder(mesh, collider.cylinder, paint);
            return;
        }
        AddBox(mesh, points, paint);
    }

    /// range に入る地形の当たり判定を集める。見えない境界の壁は、画像の範囲そのものが境界なので描かない。
    MapMesh CollectMesh(const StageMinimapSettings& settings, const MapRange& range)
    {
        constexpr float kFar = 1.0e6f;
        // 建物はどの高さでも壁になるよう、範囲を届かない低さに置く。砂地は高さで分けない。
        const Paint building{Color(0.0f, 1.0f, 0.0f, 1.0f), {-kFar, -kFar}};
        const Paint floor{Color(1.0f, 1.0f, 0.0f, 1.0f), {settings.MinFloorHeight, settings.MaxFloorHeight}};
        const Paint sand{Color(settings.IsSandWalkable ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f), {-kFar, kFar}};
        MapMesh mesh;
        const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
        for (const std::shared_ptr<ObjectBase>& object : objects->GetObjects())
        {
            if (!object->IsActive() || !object->HasStageColliders()) continue;
            if (dynamic_cast<const StageBoundaryWall*>(object.get())) continue;

            const Paint* paint = &floor;
            if (dynamic_cast<const StageGround*>(object.get()))
            {
                paint = &sand;
            }
            else if (dynamic_cast<const StageBuilding*>(object.get()))
            {
                paint = &building;
            }
            for (const Collider& collider : object->GetColliders())
            {
                if (collider.type != ColliderType::Stage || !collider.IsEnabled || collider.IsTrigger()) continue;

                AddCollider(mesh, collider, range, settings.MaxFloorHeight + kHeadClearance, *paint);
            }
        }
        return mesh;
    }

    bool CreateBuffer(ID3D11Device* device, UINT bindFlags, const void* data, std::size_t bytes, Microsoft::WRL::ComPtr<ID3D11Buffer>& outBuffer)
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(bytes);
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = bindFlags;
        D3D11_SUBRESOURCE_DATA source{};
        source.pSysMem = data;
        return SUCCEEDED(device->CreateBuffer(&desc, &source, outBuffer.GetAddressOf()));
    }
}

// ===== 準備 =====

bool StageMap::Build(const SceneDefinition& definition, float margin, std::string& error)
{
    m_AreaImages.clear();
    m_StageImage = {};
    m_ClosedDoors.clear();
    if (!definition.DefaultMinimap || !definition.Boundary) return true;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "StageMap: ResourceManager is unavailable.";
        return false;
    }
    m_Shader = resources->LoadShader("shader/SpriteVS.cso", "shader/StageMapPS.cso", error);
    if (!m_Shader) return false;

    // 親から受け継いだ姿勢も、当たり判定の形へ反映してから描く。
    CollisionSystem::GetInstance()->CollectStageCollision();
    const Vector2 stageMin = definition.Boundary->Min;
    const Vector2 stageMax = definition.Boundary->Max;
    if (!CreateImage(stageMin, stageMax, *definition.DefaultMinimap, m_StageImage, error)) return false;

    const Vector2 extent(margin, margin);
    for (const StageAreaDefinition& area : definition.StageAreas)
    {
        if (!area.Minimap) continue;

        const Vector2 min = Vector2::Max(Vector2(area.Bounds.Min.x, area.Bounds.Min.z) - extent, stageMin);
        const Vector2 max = Vector2::Min(Vector2(area.Bounds.Max.x, area.Bounds.Max.z) + extent, stageMax);
        // 境界の外にある区域へは入れない。
        if (min.x >= max.x || min.y >= max.y) continue;
        if (!CreateImage(min, max, *area.Minimap, m_AreaImages[area.Id], error)) return false;
    }
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    for (const std::shared_ptr<ObjectBase>& object : objects->GetObjects())
    {
        const std::shared_ptr<const StageDoor> door = std::dynamic_pointer_cast<const StageDoor>(object);
        if (door && !door->IsOpen())
        {
            m_ClosedDoors.push_back(door);
        }
    }
    return true;
}

// ===== 毎フレーム =====

void StageMap::Update()
{
    const auto redraw = [this](const Image& image, const StageDoor& door)
    {
        for (const Collider& collider : door.GetColliders())
        {
            if (collider.shape != ColliderShape::OBB) continue;

            // 扉は真下へ下がるので、開いた後の位置でも塞いでいた場所は同じ。
            const MapRange range = GetRange(GetCornersOBB(collider.obb));
            if (!IsOverlapping(range, {image.Min, image.Min + image.Size})) continue;

            std::string error;
            if (!DrawImage(image, range.Min, range.Max, error))
            {
                OutputDebugStringA((error + "\n").c_str());
            }
        }
    };
    std::erase_if(m_ClosedDoors, [&](const std::weak_ptr<const StageDoor>& closedDoor)
    {
        const std::shared_ptr<const StageDoor> door = closedDoor.lock();
        if (!door) return true;
        if (!door->IsOpen()) return false;

        redraw(m_StageImage, *door);
        for (const auto& [id, image] : m_AreaImages)
        {
            redraw(image, *door);
        }
        return true;
    });
}

const StageMap::Image* StageMap::FindImage(const StageAreaDefinition* area) const
{
    if (area)
    {
        const auto found = m_AreaImages.find(area->Id);
        if (found != m_AreaImages.end()) return &found->second;
    }
    return m_StageImage.View ? &m_StageImage : nullptr;
}

// ===== 細部 =====

bool StageMap::CreateImage(const Vector2& min, const Vector2& max, const StageMinimapSettings& settings, Image& outImage, std::string& error) const
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11Device* device = renderer ? renderer->GetDevice() : nullptr;
    if (!device)
    {
        error = "StageMap: Renderer is unavailable.";
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(std::ceil((max.x - min.x) * kPixelsPerMeter));
    desc.Height = static_cast<UINT>(std::ceil((max.y - min.y) * kPixelsPerMeter));
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Image image;
    HRESULT result = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(result)) result = device->CreateRenderTargetView(texture.Get(), nullptr, image.Target.GetAddressOf());
    if (SUCCEEDED(result)) result = device->CreateShaderResourceView(texture.Get(), nullptr, image.View.GetAddressOf());
    if (FAILED(result))
    {
        error = "StageMap: failed to create a map image.";
        return false;
    }
    image.Min = min;
    image.Size = Vector2(static_cast<float>(desc.Width), static_cast<float>(desc.Height)) / kPixelsPerMeter;
    image.Settings = settings;
    if (!DrawImage(image, image.Min, image.Min + image.Size, error)) return false;

    outImage = std::move(image);
    return true;
}

bool StageMap::DrawImage(const Image& image, const Vector2& min, const Vector2& max, std::string& error) const
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11Device* device = renderer ? renderer->GetDevice() : nullptr;
    ID3D11DeviceContext* context = renderer ? renderer->GetContext() : nullptr;
    if (!device || !context || !m_Shader)
    {
        error = "StageMap: Renderer is unavailable.";
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11Resource> texture;
    image.Target->GetResource(texture.GetAddressOf());
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture2D;
    HRESULT result = texture.As(&texture2D);
    D3D11_TEXTURE2D_DESC desc{};
    if (SUCCEEDED(result))
    {
        texture2D->GetDesc(&desc);
        // 高い物を手前に残すための深度。描き終えたら捨てる。
        desc.Format = DXGI_FORMAT_D32_FLOAT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    }
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    if (SUCCEEDED(result)) result = device->CreateTexture2D(&desc, nullptr, depthTexture.GetAddressOf());
    if (SUCCEEDED(result)) result = device->CreateDepthStencilView(depthTexture.Get(), nullptr, depth.GetAddressOf());
    if (FAILED(result))
    {
        error = "StageMap: failed to create a depth buffer.";
        return false;
    }

    // 描き直す部分を画素の境目に合わせ、隣の画素と隙間やずれを作らない。画像は上端が +Z 側。
    const float width = static_cast<float>(desc.Width);
    const float height = static_cast<float>(desc.Height);
    const float left = std::clamp(std::floor((min.x - image.Min.x) * kPixelsPerMeter), 0.0f, width);
    const float right = std::clamp(std::ceil((max.x - image.Min.x) * kPixelsPerMeter), 0.0f, width);
    const float lower = std::clamp(std::floor((min.y - image.Min.y) * kPixelsPerMeter), 0.0f, height);
    const float upper = std::clamp(std::ceil((max.y - image.Min.y) * kPixelsPerMeter), 0.0f, height);
    if (left >= right || lower >= upper) return true;

    const MapRange range{image.Min + Vector2(left, lower) / kPixelsPerMeter, image.Min + Vector2(right, upper) / kPixelsPerMeter};
    MapMesh mesh = CollectMesh(image.Settings, range);
    float bottom = 0.0f;
    float top = 0.0f;
    for (const Vertex3D& vertex : mesh.Vertices)
    {
        bottom = std::min(bottom, vertex.Position.y);
        top = std::max(top, vertex.Position.y);
    }
    // 一番下に印のない板を敷き、何もない場所と描き直す前の絵を消す。
    const std::uint32_t firstCorner = static_cast<std::uint32_t>(mesh.Vertices.size());
    for (const Vector2& corner : {range.Min, Vector2(range.Max.x, range.Min.y), range.Max, Vector2(range.Min.x, range.Max.y)})
    {
        mesh.AddVertex({corner.x, bottom - 1.0f, corner.y}, {Color(0.0f, 0.0f, 0.0f, 1.0f), {}});
    }
    mesh.Indices.insert(mesh.Indices.end(), {firstCorner, firstCorner + 1, firstCorner + 2, firstCorner, firstCorner + 2, firstCorner + 3});
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    Microsoft::WRL::ComPtr<ID3D11Buffer> indices;
    if (!CreateBuffer(device, D3D11_BIND_VERTEX_BUFFER, mesh.Vertices.data(), mesh.Vertices.size() * sizeof(Vertex3D), vertices) ||
        !CreateBuffer(device, D3D11_BIND_INDEX_BUFFER, mesh.Indices.data(), mesh.Indices.size() * sizeof(std::uint32_t), indices))
    {
        error = "StageMap: failed to create vertex buffers.";
        return false;
    }

    // 描画先とビューポートは呼ぶ前へ戻す。カメラの行列とその他の状態は、毎フレームの描画の始めに設定し直される。
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previousTarget;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> previousDepth;
    context->OMGetRenderTargets(1, previousTarget.GetAddressOf(), previousDepth.GetAddressOf());
    UINT viewportCount = 1;
    D3D11_VIEWPORT previousViewport{};
    context->RSGetViewports(&viewportCount, &previousViewport);

    // 一番高い物より少し上から、+Z を画像の上にして真下を見る。
    const Vector2 center = (range.Min + range.Max) * 0.5f;
    const Vector2 size = range.Max - range.Min;
    const Vector3 eye(center.x, top + 1.0f, center.y);
    const Matrix view = DirectX::XMMatrixLookAtLH(eye, eye + Vector3(0.0f, -1.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f));
    const Matrix projection = DirectX::XMMatrixOrthographicLH(size.x, size.y, 0.0f, eye.y - bottom + 2.0f);

    ID3D11RenderTargetView* target = image.Target.Get();
    context->OMSetRenderTargets(1, &target, depth.Get());
    context->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    const D3D11_VIEWPORT viewport{left, height - upper, right - left, upper - lower, 0.0f, 1.0f};
    context->RSSetViewports(1, &viewport);
    renderer->SetDepthMode(Renderer::DepthMode::ReadWrite);
    renderer->SetBlendMode(Renderer::BlendMode::Opaque);
    renderer->SetCullMode(D3D11_CULL_NONE);
    renderer->SetViewProjection(view, projection);
    renderer->SetWorldMatrix(Matrix::Identity);
    m_Shader->SetGpu();
    ID3D11Buffer* vertexBuffer = vertices.Get();
    constexpr UINT kStride = sizeof(Vertex3D);
    constexpr UINT kOffset = 0;
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetVertexBuffers(0, 1, &vertexBuffer, &kStride, &kOffset);
    context->IASetIndexBuffer(indices.Get(), DXGI_FORMAT_R32_UINT, 0);
    renderer->DrawIndexed(static_cast<UINT>(mesh.Indices.size()));

    target = previousTarget.Get();
    context->OMSetRenderTargets(1, &target, previousDepth.Get());
    if (viewportCount > 0)
    {
        context->RSSetViewports(1, &previousViewport);
    }
    return true;
}
