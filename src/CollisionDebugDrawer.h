#pragma once

#include <vector>
#include "Collider.h"

class Camera;
class GameObjectCollection;

struct CollisionDebugLine
{
    Vector3 Start;
    Vector3 End;
};

// 実際のワールド座標 Collider を線に変換し、ImGui の背景へ投影して描く。
// 深度で隠さず表示する開発用オーバーレイ。Renderer の GPU 状態は変更しない。
class CollisionDebugDrawer final
{
public:
    static std::vector<CollisionDebugLine> BuildLines(const Collider& collider);
    static bool ProjectLine(const CollisionDebugLine& line, const Matrix& viewProjection,
                            float width, float height,
                            DirectX::SimpleMath::Vector2& start, DirectX::SimpleMath::Vector2& end);
    static void Draw(const GameObjectCollection& objects, const Camera& camera, float width, float height);
};
