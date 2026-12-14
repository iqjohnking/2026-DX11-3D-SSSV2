#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Passes/FullscreenPass.h"

class Camera;
class Renderer;
class ShadowMapPass;

/// 深度バッファか陰影貼図の一段から距離の濃淡画像を作る。深度が書かれていない部分は青で表示し、ウィンドウの内容を表示できるときだけ変換する。
class ImGui_DepthView final
{
public:
    void Draw(Renderer& renderer, const Camera& camera, const ShadowMapPass& shadows);
    void Shutdown();

private:
    HRESULT EnsureResources(Renderer& renderer);

    FullscreenPass m_Pass;
    FullscreenPass m_ShadowPass;
    bool m_IsPassReady = false;
    // 0 はカメラ、1..3 は陰影の近・中・遠段。
    int m_Source = 0;
    float m_ShadowMaxDistance = 100.0f;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_Target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    UINT m_Width = 0;
    UINT m_Height = 0;
    float m_MaxDistance = 100.0f;
};
