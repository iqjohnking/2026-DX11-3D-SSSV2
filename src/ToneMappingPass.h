#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include "ToneMappingSettings.h"

class Renderer;

// Game が所有し、不透明な 3D 世界を描く HDR 描画先と Tone Mapping の GPU 資源を持つ。
// ImGui とファイル操作は含まない。
class ToneMappingPass final
{
public:
    ToneMappingPass() = default;
    ToneMappingPass(const ToneMappingPass&) = delete;
    ToneMappingPass& operator=(const ToneMappingPass&) = delete;
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    // HDR 描画先と画面の深度を結び、背景色で消去する。画面サイズの変更もここで追従する。
    HRESULT BeginScene(Renderer& renderer);
    // HDR を画面へ変換し、後続の半透明・UI 用に画面と深度を結び直す。
    void Execute(Renderer& renderer);
    const ToneMappingSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const ToneMappingSettings& settings) { m_Settings = SanitizeSettings(settings); }
    static ToneMappingSettings SanitizeSettings(ToneMappingSettings settings);

private:
    HRESULT EnsureTarget(ID3D11Device* device, UINT width, UINT height);
    ToneMappingSettings m_Settings;
    UINT m_Width = 0;
    UINT m_Height = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_Texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_Target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_FullscreenShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ToneMappingShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ParameterBuffer;
};
