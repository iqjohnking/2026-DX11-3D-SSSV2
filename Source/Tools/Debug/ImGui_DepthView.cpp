#include "Tools/Debug/ImGui_DepthView.h"

#include <algorithm>

#include <imgui.h>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"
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

void ImGui_DepthView::Draw(Renderer& renderer, const Camera& camera, const ShadowMapPass& shadows)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Depth);
    if (!isOpen) return;

    ImGui::SetNextWindowSize(ImVec2(420.0f, 300.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Depth), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        static constexpr const char* kSources[] = {"Camera", "Shadow near", "Shadow middle", "Shadow far"};
        ImGui::SetNextItemWidth(130.0f);
        ImGui::Combo("##Source", &m_Source, kSources, IM_ARRAYSIZE(kSources));
        ImGui::SameLine();

        // 陰影は Game::DrawWorld でこのフレームに描いた段を、光源から見た正方形のまま表示する。
        const bool isShadow = m_Source > 0;
        const unsigned int cascade = isShadow ? static_cast<unsigned int>(m_Source - 1) : 0;
        if (isShadow && !shadows.IsReady())
        {
            ImGui::TextDisabled("Shadows are off or not drawn this frame.");
            ImGui::End();
            return;
        }
        const float nearPlane = camera.GetNearPlane();
        const float farPlane = isShadow ? shadows.GetDebugCascadeDepthRange(cascade) : camera.GetFarPlane();
        const float minDistance = (farPlane <= 1.0f) ? nearPlane : 1.0f;
        float& maxDistance = isShadow ? m_ShadowMaxDistance : m_MaxDistance;
        ImGui::SetNextItemWidth(120.0f);
        ImGui::DragFloat("White at (m)", &maxDistance, 0.5f, minDistance, farPlane, "%.1f");
        maxDistance = std::clamp(maxDistance, minDistance, farPlane);
        ImGui::SameLine();
        ImGui::TextDisabled("Blue: nothing written");
        if (isShadow)
        {
            ImGui::TextDisabled("Seen from the light. Covers %.1f m wide, %.1f m deep. Darker = closer to the light.",
                shadows.GetDebugCascadeWidth(cascade), farPlane);
        }

        ID3D11DeviceContext* context = renderer.GetContext();
        ID3D11ShaderResourceView* depth = isShadow ? shadows.GetDebugView() : renderer.GetDepthShaderResource();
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

            HRESULT result = S_OK;
            if (isShadow)
            {
                // 正方形は表示用の画像の左上 m_Height 四方へ描く。
                const DepthViewBuffer data{static_cast<float>(cascade), farPlane, maxDistance, static_cast<float>(m_Height)};
                result = m_ShadowPass.Execute(renderer, depth, m_Target.Get(), m_Height, m_Height, &data);
            }
            else
            {
                const DepthViewBuffer data{nearPlane, farPlane, maxDistance, 0.0f};
                result = m_Pass.Execute(renderer, depth, m_Target.Get(), m_Width, m_Height, &data);
            }

            ID3D11RenderTargetView* target = previousTarget.Get();
            context->OMSetRenderTargets(1, &target, previousDepth.Get());
            if (viewportCount > 0) context->RSSetViewports(1, &previousViewport);
            context->RSSetState(previousRasterizer.Get());

            if (SUCCEEDED(result))
            {
                const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
                if (isShadow)
                {
                    ImGui::Image(m_View.Get(), ImVec2(width, width), ImVec2(0.0f, 0.0f),
                        ImVec2(static_cast<float>(m_Height) / static_cast<float>(m_Width), 1.0f));
                }
                else
                {
                    ImGui::Image(m_View.Get(), ImVec2(width, width * static_cast<float>(m_Height) / static_cast<float>(m_Width)));
                }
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
    m_ShadowPass.Shutdown();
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
        HRESULT result = m_Pass.Initialize(renderer, "shader/DepthViewPS.cso", sizeof(DepthViewBuffer));
        if (FAILED(result)) return result;
        // 陰影用も同じ 16 バイト（段・奥行き・白の距離・出力の一辺）。
        result = m_ShadowPass.Initialize(renderer, "shader/ShadowMapViewPS.cso", sizeof(DepthViewBuffer));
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
