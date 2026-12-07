#pragma once

#include <SimpleMath.h>

/// 描画用の頂点データ。インポート時の Assimp 型から変換して使用する。
struct Vertex3D
{
    DirectX::SimpleMath::Vector3 Position;
    DirectX::SimpleMath::Vector3 Normal;
    DirectX::SimpleMath::Vector3 Tangent;
    DirectX::SimpleMath::Color Color;
    DirectX::SimpleMath::Vector2 Uv;
    DirectX::SimpleMath::Vector2 Uv1{};
};
