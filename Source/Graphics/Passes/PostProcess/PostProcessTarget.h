#pragma once

#include <d3d11.h>
#include <wrl/client.h>

/// 後処理の浮動小数点描画先。色の意味や効果の順序は呼び出し側が決める。
class PostProcessTarget final
{
public:
    HRESULT EnsureSize(ID3D11Device* device, UINT width, UINT height);
    void Reset();
    ID3D11RenderTargetView* GetTarget() const { return m_Target.Get(); }
    ID3D11ShaderResourceView* GetView() const { return m_View.Get(); }
    UINT GetWidth() const { return m_Width; }
    UINT GetHeight() const { return m_Height; }

private:
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_Target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    UINT m_Width = 0;
    UINT m_Height = 0;
};
