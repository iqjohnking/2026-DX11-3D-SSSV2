#include "UI/HUD/MinimapUI.h"

#include <cmath>
#include <cstddef>
#include <memory>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Vector2;

namespace
{
    // MinimapPS.hlsl の MinimapBuffer と同じ並び。
    struct MinimapBuffer
    {
        Vector2 MapMin;
        Vector2 MapSize;
        Vector2 PlayerPosition;
        Vector2 PlayerForward;
        Vector2 ViewForward;
        float ViewHalfAngle;
        float WorldRadius;
        float Size;
        float Scale;
        float ViewLength;
        float PlayerSize;
        Color FloorColor;
        Color SandColor;
        Color BlockedColor;
        Color WallColor;
        Color LineColor;
        Color ViewColor;
        Color FrameColor;
        Color PlayerColor;
    };
    static_assert(sizeof(MinimapBuffer) == 192);
    static_assert(offsetof(MinimapBuffer, ViewForward) == 32);
    static_assert(offsetof(MinimapBuffer, Size) == 48);
    static_assert(offsetof(MinimapBuffer, FloorColor) == 64);
}

bool MinimapUI::Initialize(const MinimapUISettings& settings, std::string& error)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    ID3D11Device* device = renderer ? renderer->GetDevice() : nullptr;
    if (!device)
    {
        error = "MinimapUI: Renderer is unavailable.";
        return false;
    }
    // 地図は描くたびに差し替えるので、Sprite には白い画像を持たせておく。
    const std::shared_ptr<Texture> white = std::make_shared<Texture>();
    if (!white->CreateWhite(TextureSamplingMode::Raw))
    {
        error = "MinimapUI: failed to create a white texture.";
        return false;
    }
    if (!m_Quad.Initialize(white, error, "shader/MinimapPS.cso")) return false;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(MinimapBuffer);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&desc, nullptr, m_Buffer.ReleaseAndGetAddressOf())))
    {
        error = "MinimapUI: failed to create a constant buffer.";
        return false;
    }
    m_Settings = settings;
    return true;
}

void MinimapUI::Draw(Renderer& renderer, const Camera& camera, const MinimapUIState& state, float scale)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context || !m_Buffer || !state.Map) return;

    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    const float size = m_Settings.Size * scale;
    if (!m_Quad.SetSize({size, size})) return;

    // 画面の横方向に見えている角度の半分。
    const float viewHalfAngle = std::atan(std::tan(camera.GetFieldOfView() * 0.5f) * width / height);
    const MinimapBuffer buffer{state.MapMin, state.MapSize, state.PlayerPosition, state.PlayerForward, state.ViewForward,
        viewHalfAngle, m_Settings.WorldRadius, m_Settings.Size, scale, m_Settings.ViewLength, m_Settings.PlayerSize,
        m_Settings.FloorColor, m_Settings.SandColor, m_Settings.BlockedColor, m_Settings.WallColor,
        m_Settings.LineColor, m_Settings.ViewColor, m_Settings.FrameColor, m_Settings.PlayerColor};
    context->UpdateSubresource(m_Buffer.Get(), 0, nullptr, &buffer, 0, 0);
    ID3D11Buffer* constants = m_Buffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::kMinimap, 1, &constants);
    context->PSSetShaderResources(ShaderSlots::kMinimapTexture, 1, &state.Map);

    const float halfSize = size * 0.5f;
    m_Quad.SetWorldPosition({width - m_Settings.Right * scale - halfSize, height - m_Settings.Bottom * scale - halfSize, 0.0f});
    m_Quad.Draw();

    // 扉が開いた時に同じ画像へ描き直せるよう、入力から外す。
    ID3D11ShaderResourceView* empty = nullptr;
    context->PSSetShaderResources(ShaderSlots::kMinimapTexture, 1, &empty);
}
