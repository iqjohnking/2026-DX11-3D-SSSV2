#pragma once

#include <string>
#include <d3d11.h>
#include <wrl/client.h>

// ビルド済みの VS・PS、必要な場合の GS と頂点入力レイアウトを所有する。
class Shader final
{
public:
    bool Create(
        const std::string& vertexShaderPath,
        const std::string& pixelShaderPath,
        std::string& error,
        bool isSkinned = false,
        const std::string& geometryShaderPath = {});
    void SetGpu() const;
    // 陰影パスの PS を維持し、頂点側だけ設定する。
    void SetVertexGpu() const;
    bool IsValid() const { return m_VertexShader && m_PixelShader && m_InputLayout; }
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PixelShader;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> m_GeometryShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_InputLayout;
};
