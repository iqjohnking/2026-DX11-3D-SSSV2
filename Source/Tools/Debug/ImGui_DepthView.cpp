#include "Tools/Debug/ImGui_DepthView.h"

#include <algorithm>

#include <imgui.h>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Tools/ImGui_ToolLayout.h"

namespace
{
    struct DepthViewBuffer
    {
        float NearPlane;
        float FarPlane;
        float MaxDistance;
        float Padding;
    };
    static_assert(sizeof(DepthViewBuffer) == 16);
}

// ===== 毎フレーム =====

void ImGui_DepthView::Draw(Renderer& renderer, const Camera& camera)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Depth);
    if (!isOpen) return;

    ImGui::SetNextWindowSize(ImVec2(420.0f, 300.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Depth), &isOpen))
    {
        const float nearPlane = camera.GetNearPlane();
        const float farPlane = camera.GetFarPlane();
        const float minDistance = (farPlane <= 1.0f) ? nearPlane : 1.0f;
        ImGui::SetNextItemWidth(160.0f);
        ImGui::DragFloat("White at (m)", &m_MaxDistance, 0.5f, minDistance, farPlane, "%.1f");
        m_MaxDistance = std::clamp(m_MaxDistance, minDistance, farPlane);
        ImGui::SameLine();
        ImGui::TextDisabled("Blue: nothing written");

        ID3D11DeviceContext* context = renderer.GetContext();
        ID3D11ShaderResourceView* depth = renderer.GetDepthShaderResource();
        if (context && depth && SUCCEEDED(EnsureResources(renderer)))
        {
            // 全画面パスは描画先と表示範囲を変えるので、後続の描画のために元へ戻す。
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previousTarget;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilView> previousDepth;
            context->OMGetRenderTargets(1, previousTarget.GetAddressOf(), previousDepth.GetAddressOf());
            UINT viewportCount = 1;
            D3D11_VIEWPORT previousViewport{};
            context->RSGetViewports(&viewportCount, &previousViewport);
            Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
            context->RSGetState(previousRasterizer.GetAddressOf());

            const DepthViewBuffer data{nearPlane, farPlane, m_MaxDistance, 0.0f};
            const HRESULT result = m_Pass.Execute(renderer, depth, m_Target.Get(), m_Width, m_Height, &data);

            ID3D11RenderTargetView* target = previousTarget.Get();
            context->OMSetRenderTargets(1, &target, previousDepth.Get());
            if (viewportCount > 0) context->RSSetViewports(1, &previousViewport);
            context->RSSetState(previousRasterizer.Get());

            if (SUCCEEDED(result))
            {
                const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
                ImGui::Image(m_View.Get(), ImVec2(width, width * static_cast<float>(m_Height) / static_cast<float>(m_Width)));
            }
        }
        else
        {
            ImGui::TextDisabled("Depth view is unavailable.");
        }
    }
    ImGui::End();
}

// ===== 終了 =====

void ImGui_DepthView::Shutdown()
{
    m_Pass.Shutdown();
    m_IsPassReady = false;
    m_Target.Reset();
    m_View.Reset();
    m_Width = m_Height = 0;
}

// ===== 細部 =====

HRESULT ImGui_DepthView::EnsureResources(Renderer& renderer)
{
    if (!m_IsPassReady)
    {
        const HRESULT result = m_Pass.Initialize(renderer, "shader/DepthViewPS.cso", sizeof(DepthViewBuffer));
        if (FAILED(result)) return result;
        m_IsPassReady = true;
    }
    if (m_View && m_Width == renderer.GetWidth() && m_Height == renderer.GetHeight()) return S_OK;

    m_Target.Reset();
    m_View.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = renderer.GetWidth();
    desc.Height = renderer.GetHeight();
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    HRESULT result = renderer.GetDevice()->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(result)) result = renderer.GetDevice()->CreateRenderTargetView(texture.Get(), nullptr, m_Target.GetAddressOf());
    if (SUCCEEDED(result)) result = renderer.GetDevice()->CreateShaderResourceView(texture.Get(), nullptr, m_View.GetAddressOf());
    if (FAILED(result))
    {
        m_Target.Reset();
        m_View.Reset();
        return result;
    }
    m_Width = desc.Width;
    m_Height = desc.Height;
    return S_OK;
}
