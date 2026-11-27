#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Passes/FullscreenPass.h"

class Camera;
class Renderer;

// 現在の深度バッファを距離の灰色に直し、小さなウィンドウへ出す。ウィンドウが開いている間だけ変換する。
class ImGui_DepthView final
{
public:
    void Draw(Renderer& renderer, const Camera& camera);
    void Shutdown();

private:
    HRESULT EnsureResources(Renderer& renderer);

    FullscreenPass m_Pass;
    bool m_IsPassReady = false;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_Target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    UINT m_Width = 0;
    UINT m_Height = 0;
    float m_MaxDistance = 100.0f;
};
