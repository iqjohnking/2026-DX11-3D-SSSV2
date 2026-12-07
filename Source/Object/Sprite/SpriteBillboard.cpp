#include "Object/Sprite/SpriteBillboard.h"

#include "Graphics/Device/Renderer.h"

using namespace DirectX::SimpleMath;

void SpriteBillboard::Draw()
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const Transform transform = GetWorldTransform();
    const Vector3 position = transform.GetPosition();
    const Matrix& view = renderer->GetViewMatrix();
    Vector3 forward = position - renderer->GetCameraPosition();
    // カメラと同じ位置にある場合も、ゼロ長のベクトルを正規化しない。
    if (forward.LengthSquared() < 1.0e-6f)
    {
        forward = {view._13, view._23, view._33};
    }
    forward.Normalize();
    Vector3 right = Vector3::Up.Cross(forward);
    // 真上・真下では、カメラの右方向を使って姿勢を安定させる。
    if (right.LengthSquared() < 1.0e-6f)
    {
        right = {view._11, view._21, view._31};
    }
    right.Normalize();
    const Vector3 up = forward.Cross(right);
    const Matrix facing(
        right.x,
        right.y,
        right.z,
        0.0f,
        up.x,
        up.y,
        up.z,
        0.0f,
        forward.x,
        forward.y,
        forward.z,
        0.0f,
        position.x,
        position.y,
        position.z,
        1.0f);
    DrawInFrame(facing);
}

void SpriteBillboard::DrawInFrame(const Matrix& frame)
{
    const Transform transform = GetWorldTransform();
    const Vector3& scale = transform.GetScale();
    // 共通頂点は下が +Y。ワールドの上方向へ合わせるため Y を反転する。
    const Matrix world = Matrix::CreateScale(scale.x, -scale.y, 1.0f) *
        Matrix::CreateRotationZ(-transform.GetRotation().z) * frame;
    DrawQuad(world);
}
