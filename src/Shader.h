#pragma once

#include <string>
#include <d3d11.h>
#include <wrl/client.h>

// ビルド済みの VS・PS と Vertex3D 用の入力レイアウトを所有する。
class Shader final
{
public:
    bool Create(const std::string& vertexShaderPath, const std::string& pixelShaderPath, std::string& error,
                bool skinned = false);
    void SetGpu() const;
    bool IsValid() const { return m_VertexShader && m_PixelShader && m_InputLayout; }
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_InputLayout;
};
