#include "CollisionDebugDrawer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <imgui.h>
#include "Camera.h"
#include "LucianCharacter.h"
#include "ObjectManager.h"

namespace
{
    // 円周を近似する線分数。増やすほど滑らかになる。
    constexpr int kCircleSegments = 24;

    // カプセル端部の四分円を近似する分割数。
    constexpr int kCapSegments = 6;

    // 長さの退化や透視除算のゼロ付近を判定するしきい値。
    constexpr float kEpsilon = 1.0e-6f;

    // IK の判定結果を線分にして、既存の投影処理で画面へ描く。
    void DrawFootIK(
        const FootIK::DebugLegs& legs,
        const Matrix& viewProjection,
        float width,
        float height,
        const ImVec2& origin,
        ImDrawList& drawList)
    {
        const auto drawLine = [&](const Vector3& from, const Vector3& to, ImU32 color)
        {
            DirectX::SimpleMath::Vector2 start, end;
            if (CollisionDebugDrawer::ProjectLine({from, to}, viewProjection, width, height, start, end))
            {
                drawList.AddLine(
                    ImVec2(origin.x + start.x, origin.y + start.y),
                    ImVec2(origin.x + end.x, origin.y + end.y),
                    color,
                    2.0f);
            }
        };
        const auto drawCross = [&](const Vector3& point, ImU32 color)
        {
            constexpr float kMarkerHalfSize = 0.035f;
            for (const Vector3& axis : {Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ})
                drawLine(point - axis * kMarkerHalfSize, point + axis * kMarkerHalfSize, color);
        };
        for (const FootIK::DebugLeg& leg : legs)
        {
            if (!leg.Active) continue;
            // 緑は補正済み、橙は面を検出したが補正なし、赤は面なし。
            ImU32 probeColor = IM_COL32(255, 80, 80, 255);
            if (leg.Applied) probeColor = IM_COL32(80, 255, 80, 255);
            else if (leg.HasSurface) probeColor = IM_COL32(255, 160, 40, 255);
            drawLine(leg.ProbeStart, leg.ProbeEnd, probeColor);
            drawCross(leg.SamplePoint, IM_COL32(255, 220, 0, 255));
            if (leg.HasSurface)
            {
                constexpr ImU32 kSurfaceColor = IM_COL32(0, 220, 255, 255);
                drawCross(leg.SurfacePoint, kSurfaceColor);
                drawLine(leg.SurfacePoint, leg.SurfacePoint + leg.SurfaceNormal * 0.15f, kSurfaceColor);
            }
            drawCross(leg.CorrectedPoint, IM_COL32(255, 255, 255, 255));
        }
    }

    // 座標に NaN や無限大が含まれていないか確認する。
    bool IsFinite(const Vector3& point)
    {
        return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
    }

    // 両端が有効な線分だけをワールド座標の描画リストへ追加する。
    void AddLine(std::vector<CollisionDebugLine>& lines, const Vector3& start, const Vector3& end)
    {
        if (IsFinite(start) && IsFinite(end)) lines.push_back({start, end});
    }

    // 中心と平面内の二軸から円周を作り、短い線分として追加する。
    void AddRing(
        std::vector<CollisionDebugLine>& lines,
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisY,
        float radius)
    {
        if (!std::isfinite(radius) || radius <= 0.0f) return;
        for (int i = 0; i < kCircleSegments; ++i)
        {
            const float a = DirectX::XM_2PI * static_cast<float>(i) / kCircleSegments;
            const float b = DirectX::XM_2PI * static_cast<float>(i + 1) / kCircleSegments;
            AddLine(
                lines,
                center + radius * (axisX * std::cos(a) + axisY * std::sin(a)),
                center + radius * (axisX * std::cos(b) + axisY * std::sin(b)));
        }
    }

    // 互いに直交する三つの円で球の輪郭を表す。
    void AddSphere(std::vector<CollisionDebugLine>& lines, const Vector3& center, float radius)
    {
        AddRing(lines, center, Vector3::UnitX, Vector3::UnitY, radius);
        AddRing(lines, center, Vector3::UnitY, Vector3::UnitZ, radius);
        AddRing(lines, center, Vector3::UnitZ, Vector3::UnitX, radius);
    }

    // 中心と三方向の半辺ベクトルから八頂点と十二辺を作る。AABB と OBB で共用する。
    void AddBox(
        std::vector<CollisionDebugLine>& lines,
        const Vector3& center,
        const Vector3& halfX,
        const Vector3& halfY,
        const Vector3& halfZ)
    {
        std::array<Vector3, 8> corners;
        // 頂点番号の各ビットを使い、半辺の正負と隣接頂点を決める。辺は重複追加しない。
        for (unsigned int i = 0; i < corners.size(); ++i)
            corners[i] = center + ((i & 1) ? halfX : -halfX) +
                                  ((i & 2) ? halfY : -halfY) + ((i & 4) ? halfZ : -halfZ);
        // 頂点番号の各ビットを使い、半辺の正負と隣接頂点を決める。辺は重複追加しない。
        for (unsigned int i = 0; i < corners.size(); ++i)
            for (unsigned int axis : {1u, 2u, 4u})
                if (i < (i ^ axis)) AddLine(lines, corners[i], corners[i ^ axis]);
    }

    // 法線に垂直な二本の単位軸を作る。平行になりにくい基準軸を選ぶ。
    void GetPlaneAxes(Vector3 normal, Vector3& axisX, Vector3& axisY)
    {
        normal.Normalize();
        const Vector3 reference = (std::abs(normal.y) < 0.9f) ? Vector3::UnitY : Vector3::UnitX;
        axisX = normal.Cross(reference);
        axisX.Normalize();
        axisY = normal.Cross(axisX);
    }

    // 中心線の両端に円と半球の輪郭を作り、側面の四本の線で結ぶ。
    void AddCapsule(std::vector<CollisionDebugLine>& lines, const BoundingCapsule& capsule)
    {
        if (!IsFinite(capsule.StartPoint) || !IsFinite(capsule.EndPoint) ||
            !std::isfinite(capsule.Radius) || capsule.Radius <= 0.0f) return;
        Vector3 axis = capsule.EndPoint - capsule.StartPoint;
        // 中心線がほぼゼロなら球として表示し、方向の正規化を避ける。
        if (axis.LengthSquared() < kEpsilon)
        {
            AddSphere(lines, capsule.StartPoint, capsule.Radius);
            return;
        }
        axis.Normalize();
        Vector3 sideX, sideY;
        GetPlaneAxes(axis, sideX, sideY);
        AddRing(lines, capsule.StartPoint, sideX, sideY, capsule.Radius);
        AddRing(lines, capsule.EndPoint, sideX, sideY, capsule.Radius);
        for (int side = 0; side < 4; ++side)
        {
            const float angle = DirectX::XM_PIDIV2 * static_cast<float>(side);
            const Vector3 radial = sideX * std::cos(angle) + sideY * std::sin(angle);
            AddLine(
                lines,
                capsule.StartPoint + radial * capsule.Radius,
                capsule.EndPoint + radial * capsule.Radius);
            // 各側面方向について、両端から外向きに半球の弧を追加する。
            for (int part = 0; part < kCapSegments; ++part)
            {
                const float a = DirectX::XM_PIDIV2 * static_cast<float>(part) / kCapSegments;
                const float b = DirectX::XM_PIDIV2 * static_cast<float>(part + 1) / kCapSegments;
                for (int end = 0; end < 2; ++end)
                {
                    const Vector3 center = end ? capsule.EndPoint : capsule.StartPoint;
                    const Vector3 outward = end ? axis : -axis;
                    AddLine(
                        lines,
                        center + capsule.Radius * (radial * std::cos(a) + outward * std::sin(a)),
                        center + capsule.Radius * (radial * std::cos(b) + outward * std::sin(b)));
                }
            }
        }
    }
}

//////////////////////
// namespace is over /
//////////////////////

// 有効な Collider を形状別のワールド座標線分へ変換する。衝突データ自体は変更しない。
std::vector<CollisionDebugLine> CollisionDebugDrawer::BuildLines(const Collider& collider)
{
    std::vector<CollisionDebugLine> lines;
    if (!collider.Enabled) return lines;
    switch (collider.type)
    {
    // 形状なしの場合は線を生成しない。
    case ColliderType::None: break;
    // 線分は始点と終点をそのまま結ぶ。
    case ColliderType::Segment:
        AddLine(lines, collider.segment.StartPoint, collider.segment.EndPoint);
        break;
    case ColliderType::Plane:
    {
        // 無限平面の表示だけ有限サイズに切り取る。衝突範囲は変更しない。
        const CollisionPlane& plane = collider.plane;
        if (!IsFinite(plane.Normal) || plane.Normal.LengthSquared() < kEpsilon ||
            !std::isfinite(collider.planeSize) || collider.planeSize <= 0.0f) break;
        Vector3 x, y;
        GetPlaneAxes(plane.Normal, x, y);
        x *= collider.planeSize * 0.5f;
        y *= collider.planeSize * 0.5f;
        const std::array<Vector3, 4> corners{plane.Point - x - y, plane.Point + x - y,
                                            plane.Point + x + y, plane.Point - x + y};
        for (std::size_t i = 0; i < corners.size(); ++i)
            AddLine(lines, corners[i], corners[(i + 1) % corners.size()]);
        break;
    }
    // 球は三方向の円で表示する。
    case ColliderType::Sphere:
        AddSphere(lines, collider.sphere.Center, collider.sphere.Radius);
        break;
    // カプセルは中心線の向きに合わせた側面と丸い端部で表示する。
    case ColliderType::Capsule:
        AddCapsule(lines, collider.capsule);
        break;
    // 直立円柱は上下の円と四方向の側面線で表示する。
    case ColliderType::Cylinder:
    {
        const BoundingCylinder& cylinder = collider.cylinder;
        if (!std::isfinite(cylinder.Height) || cylinder.Height <= 0.0f ||
            !std::isfinite(cylinder.Radius) || cylinder.Radius <= 0.0f) break;
        const Vector3 top = cylinder.Center + Vector3::UnitY * cylinder.Height * 0.5f;
        const Vector3 bottom = cylinder.Center - Vector3::UnitY * cylinder.Height * 0.5f;
        AddRing(lines, top, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        AddRing(lines, bottom, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        for (const DirectX::SimpleMath::Vector3& direction : {Vector3::UnitX, -Vector3::UnitX, Vector3::UnitZ, -Vector3::UnitZ})
            AddLine(lines, top + direction * cylinder.Radius, bottom + direction * cylinder.Radius);
        break;
    }
    // 軸平行ボックスは最小・最大座標から中心と各半辺を求める。
    case ColliderType::AABB:
    {
        const Vector3 size = collider.aabb.Max - collider.aabb.Min;
        if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) break;
        AddBox(
            lines,
            (collider.aabb.Min + collider.aabb.Max) * 0.5f,
            Vector3::UnitX * size.x * 0.5f,
            Vector3::UnitY * size.y * 0.5f,
            Vector3::UnitZ * size.z * 0.5f);
        break;
    }
    // 有向ボックスは保存済みの中心・ローカル軸・辺長を使って表示する。
    case ColliderType::OBB:
    {
        const BoundingBoxOBB& box = collider.obb;
        if (box.LengthX <= 0.0f || box.LengthY <= 0.0f || box.LengthZ <= 0.0f) break;
        AddBox(
            lines,
            box.WorldCenter,
            box.AxisX * box.LengthX * 0.5f,
            box.AxisY * box.LengthY * 0.5f,
            box.AxisZ * box.LengthZ * 0.5f);
        break;
    }
    // Ramp の八頂点を既定の十二辺で結ぶ。重なる辺や退化した辺も定義どおりに扱う。
    case ColliderType::Ramp:
    {
        constexpr std::size_t edges[12][2] = {
            {0,1}, {1,2}, {2,3}, {3,0}, {4,5}, {5,6}, {6,7}, {7,4}, {0,4}, {1,5}, {2,6}, {3,7}};
        for (const std::size_t (&edge)[2] : edges)
            AddLine(lines, collider.ramp.Vertices[edge[0]], collider.ramp.Vertices[edge[1]]);
        break;
    }
    // 四角形の四隅を順番に結び、最後の頂点から最初へ閉じる。
    case ColliderType::Quad:
        for (std::size_t i = 0; i < collider.quad.Corners.size(); ++i)
            AddLine(lines, collider.quad.Corners[i], collider.quad.Corners[(i + 1) % 4]);
        break;
    }
    return lines;
}

// ワールド線分を視錐台で切り取り、画面内の二次元座標へ変換する。表示できない場合は false。
bool CollisionDebugDrawer::ProjectLine(
    const CollisionDebugLine& line,
    const Matrix& viewProjection,
    float width,
    float height,
    DirectX::SimpleMath::Vector2& start,
    DirectX::SimpleMath::Vector2& end)
{
    using DirectX::SimpleMath::Vector4;
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) return false;
    // 両端を同次クリップ座標へ変換する。w による除算は切り取りの後で行う。
    Vector4 a = Vector4::Transform(Vector4(line.Start.x, line.Start.y, line.Start.z, 1.0f), viewProjection);
    Vector4 b = Vector4::Transform(Vector4(line.End.x, line.End.y, line.End.z, 1.0f), viewProjection);
    const auto finite = [](const Vector4& point)
    { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && std::isfinite(point.w); };
    if (!finite(a) || !finite(b)) return false;
    // 除算前に視錐台の六面で切り取り、背後や近距離の線が画面全体へ飛ぶのを防ぐ。
    float enter = 0.0f, leave = 1.0f;
    // 左・右・下・上・近・遠の各境界に対する内側距離。DirectX の奥行き範囲は 0～w。
    const std::array<float, 6> distanceA{a.x+a.w, a.w-a.x, a.y+a.w, a.w-a.y, a.z, a.w-a.z};
    const std::array<float, 6> distanceB{b.x+b.w, b.w-b.x, b.y+b.w, b.w-b.y, b.z, b.w-b.z};
    // 両端が同じ境界の外なら破棄し、境界をまたぐ場合は線分の有効区間を狭める。
    for (std::size_t i = 0; i < distanceA.size(); ++i)
    {
        if (distanceA[i] < 0.0f && distanceB[i] < 0.0f) return false;
        if (distanceA[i] < 0.0f || distanceB[i] < 0.0f)
        {
            const float t = distanceA[i] / (distanceA[i] - distanceB[i]);
            if (distanceA[i] < 0.0f) enter = std::max(enter, t);
            else leave = std::min(leave, t);
        }
    }
    if (enter > leave) return false;
    // 求めた進入・退出位置で両端を切り詰める。
    const Vector4 delta = b - a;
    b = a + delta * leave;
    a += delta * enter;
    if (a.w <= kEpsilon || b.w <= kEpsilon) return false;
    // 透視除算後の座標をピクセルへ変換する。画面の Y 軸は下向きなので符号を反転する。
    start = {(a.x/a.w + 1.0f) * width * 0.5f, (1.0f - a.y/a.w) * height * 0.5f};
    end = {(b.x/b.w + 1.0f) * width * 0.5f, (1.0f - b.y/b.w) * height * 0.5f};
    return true;
}

// 有効な世界物件の Collider を集め、ImGui の背景描画リストへ線を描く。
void CollisionDebugDrawer::Draw(
    const ObjectManager& objects,
    const Camera& camera,
    float width,
    float height)
{
    if (!ImGui::GetCurrentContext() || width <= 0.0f || height <= 0.0f) return;
    // 現在のカメラと表示領域の縦横比から投影行列を作る。
    const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(width / height);
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    // 投影結果は表示領域内の座標なので、ImGui ビューポートの原点を加えて描画する。
    const ImVec2 origin = ImGui::GetMainViewport()->Pos;
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        if (const auto* lucian = dynamic_cast<const LucianCharacter*>(object.get()); lucian && lucian->IsAlive())
        {
            DrawFootIK(
                lucian->GetAnimationController().GetFootIKDebugLegs(),
                viewProjection,
                width,
                height,
                origin,
                *drawList);
        }
        for (const Collider& collider : object->GetColliders())
        {
            // トリガーは黄色、それ以外の衝突形状は緑色で区別する。
            const ImU32 color = collider.IsTrigger() ? IM_COL32(255, 220, 0, 255) : IM_COL32(0, 255, 100, 255);
            // 形状の各線分を画面へ投影して描く。深度バッファを使わないため、物体の裏側も表示される。
            for (const CollisionDebugLine& line : BuildLines(collider))
            {
                DirectX::SimpleMath::Vector2 start, end;
                if (ProjectLine(line, viewProjection, width, height, start, end))
                    drawList->AddLine(
                        ImVec2(origin.x + start.x, origin.y + start.y),
                        ImVec2(origin.x + end.x, origin.y + end.y),
                        color,
                        1.5f);
            }
        }
    }
}
