#include "Graphics/Passes/GroundDecalPass.h"

#include <algorithm>
#include <cmath>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"

using namespace DirectX::SimpleMath;

namespace
{
    // GroundDecalPS.hlsl の GroundDecalBuffer と同じ並び。
    struct DecalBuffer
    {
        Matrix InverseViewProjection;
        Color DecalColor;
        Vector3 Center;
        float Radius;
        Vector2 UvPosition;
        Vector2 UvSize;
        float HalfHeight;
        float Padding[3];
    };
    static_assert(sizeof(DecalBuffer) == 128);

    // 円を囲む箱を画面へ投影した画素範囲。箱が画面外なら空、角がカメラの後ろなら全画面を返す。
    D3D11_RECT ProjectBox(const GroundDecalPass::Decal& decal, const Matrix& viewProjection, UINT width, UINT height)
    {
        const D3D11_RECT fullScreen{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        float left = static_cast<float>(width), top = static_cast<float>(height), right = 0.0f, bottom = 0.0f;
        for (int corner = 0; corner < 8; ++corner)
        {
            const Vector3 offset((corner & 1) ? decal.Radius : -decal.Radius, (corner & 2) ? decal.HalfHeight : -decal.HalfHeight,
                (corner & 4) ? decal.Radius : -decal.Radius);
            const Vector4 clip = Vector4::Transform(Vector4(decal.Center.x + offset.x, decal.Center.y + offset.y,
                decal.Center.z + offset.z, 1.0f), viewProjection);
            // 近平面をまたぐ角は投影が反転するため、範囲を絞らない。
            if (clip.w <= 1.0e-4f) return fullScreen;

            const float x = (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(width);
            const float y = (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(height);
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
        return {static_cast<LONG>(std::clamp(std::floor(left), 0.0f, static_cast<float>(width))),
            static_cast<LONG>(std::clamp(std::floor(top), 0.0f, static_cast<float>(height))),
            static_cast<LONG>(std::clamp(std::ceil(right), 0.0f, static_cast<float>(width))),
            static_cast<LONG>(std::clamp(std::ceil(bottom), 0.0f, static_cast<float>(height)))};
    }
}

// ===== 準備 =====

std::shared_ptr<GroundDecalPass> GroundDecalPass::GetInstance()
{
    static std::shared_ptr<GroundDecalPass> instance(new GroundDecalPass());
    return instance;
}

HRESULT GroundDecalPass::Initialize(Renderer& renderer)
{
    Shutdown();
    HRESULT result = m_Pass.Initialize(renderer, "shader/GroundDecalPS.cso", sizeof(DecalBuffer));
    if (FAILED(result)) return result;

    D3D11_DEPTH_STENCIL_DESC desc{};
    desc.DepthEnable = FALSE;
    desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    desc.StencilEnable = TRUE;
    desc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    desc.StencilWriteMask = 0;
    desc.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_EQUAL};
    desc.BackFace = desc.FrontFace;
    ID3D11Device* device = renderer.GetDevice();
    result = device ? device->CreateDepthStencilState(&desc, m_ReceiverTest.GetAddressOf()) : E_UNEXPECTED;
    if (FAILED(result))
    {
        Shutdown();
    }
    return result;
}

// ===== 毎フレーム =====

HRESULT GroundDecalPass::Draw(Renderer& renderer, const Texture& texture, const Decal& decal)
{
    if (!m_ReceiverTest) return E_NOT_VALID_STATE;

    ID3D11ShaderResourceView* image = texture.GetShaderResourceView();
    ID3D11ShaderResourceView* depth = renderer.GetDepthShaderResource();
    ID3D11RenderTargetView* target = renderer.GetBackBufferTarget();
    ID3D11DepthStencilView* readOnlyDepth = renderer.GetReadOnlyDepthTarget();
    if (!image || !depth || !target || !readOnlyDepth || !std::isfinite(decal.Radius) || decal.Radius <= 0.0f || decal.HalfHeight <= 0.0f)
    {
        return E_INVALIDARG;
    }
    const Matrix viewProjection = renderer.GetViewMatrix() * renderer.GetProjectionMatrix();
    const D3D11_RECT scissor = ProjectBox(decal, viewProjection, renderer.GetWidth(), renderer.GetHeight());
    // 画面に映らない円は描かない。
    if (scissor.right <= scissor.left || scissor.bottom <= scissor.top) return S_OK;

    const DecalBuffer data{viewProjection.Invert(), decal.Color,
        decal.Center, decal.Radius, decal.UvPosition, decal.UvSize, decal.HalfHeight, {}};
    // 円を囲む箱の画面範囲だけで PS を動かす。範囲の外の画素と、地形でない画素（角色・道具・空）は PS に入らない。
    // 深度は読み取り専用で結ぶので、同じ深度を SRV として読める。
    FullscreenPass::Options options;
    options.IsAlphaBlended = true;
    options.Scissor = &scissor;
    options.ReadOnlyDepth = readOnlyDepth;
    options.DepthState = m_ReceiverTest.Get();
    options.StencilReference = Renderer::kStencilGroundDecalReceiver;
    const HRESULT result = m_Pass.Execute(renderer, image, target, renderer.GetWidth(), renderer.GetHeight(), &data, depth, options);
    // 全画面パスは深度を外して描くので、続く重ね描きのために戻す。
    renderer.BindBackBuffer();
    renderer.SetDepthMode(Renderer::DepthMode::ReadOnly);
    renderer.SetBlendMode(Renderer::BlendMode::Alpha);
    return result;
}

// ===== 終了 =====

void GroundDecalPass::Shutdown()
{
    m_ReceiverTest.Reset();
    m_Pass.Shutdown();
}
