#include "Graphics/Material/Shader.h"

#include <cstddef>
#include <filesystem>

#include <d3dcompiler.h>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Model/SkinnedVertex3D.h"
#include "Graphics/Model/Vertex3D.h"

bool Shader::Create(
    const std::string& vertexShaderPath,
    const std::string& pixelShaderPath,
    std::string& error,
    bool isSkinned,
    const std::string& geometryShaderPath)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (!device)
    {
        error = "Renderer must be initialized before creating shaders.";
        return false;
    }
    Microsoft::WRL::ComPtr<ID3DBlob> vertexCode, pixelCode, geometryCode;
    try
    {
        const std::filesystem::path vertexPath = std::filesystem::path(std::u8string(vertexShaderPath.begin(), vertexShaderPath.end()));
        const std::filesystem::path pixelPath = std::filesystem::path(std::u8string(pixelShaderPath.begin(), pixelShaderPath.end()));
        if (FAILED(D3DReadFileToBlob(vertexPath.c_str(), vertexCode.GetAddressOf())))
        {
            error = "Failed to read vertex shader: " + vertexShaderPath;
            return false;
        }
        if (FAILED(D3DReadFileToBlob(pixelPath.c_str(), pixelCode.GetAddressOf())))
        {
            error = "Failed to read pixel shader: " + pixelShaderPath;
            return false;
        }
        if (!geometryShaderPath.empty())
        {
            const std::filesystem::path geometryPath = std::filesystem::path(
                std::u8string(geometryShaderPath.begin(), geometryShaderPath.end()));
            if (FAILED(D3DReadFileToBlob(geometryPath.c_str(), geometryCode.GetAddressOf())))
            {
                error = "Failed to read geometry shader: " + geometryShaderPath;
                return false;
            }
        }
    }
    catch (const std::filesystem::filesystem_error& exception)
    {
        error = exception.what();
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> geometryShader;
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex3D, Position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex3D, Normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex3D, Tangent), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex3D, Color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex3D, Uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex3D, Uv1), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, offsetof(SkinnedVertex3D, BoneIndices), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(SkinnedVertex3D, BoneWeights), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    static_assert(offsetof(SkinnedVertex3D, Vertex) == 0);
    if (FAILED(device->CreateVertexShader(
        vertexCode->GetBufferPointer(),
        vertexCode->GetBufferSize(),
        nullptr,
        vertexShader.GetAddressOf())) ||
        FAILED(device->CreatePixelShader(
            pixelCode->GetBufferPointer(),
            pixelCode->GetBufferSize(),
            nullptr,
            pixelShader.GetAddressOf())) ||
        FAILED(device->CreateInputLayout(
            layout,
            isSkinned ? ARRAYSIZE(layout) : 6,
            vertexCode->GetBufferPointer(),
            vertexCode->GetBufferSize(),
            inputLayout.GetAddressOf())))
    {
        error = "Failed to create shader or input layout: " + vertexShaderPath + ", " + pixelShaderPath;
        return false;
    }
    if (geometryCode && FAILED(device->CreateGeometryShader(
        geometryCode->GetBufferPointer(),
        geometryCode->GetBufferSize(),
        nullptr,
        geometryShader.GetAddressOf())))
    {
        error = "Failed to create geometry shader: " + geometryShaderPath;
        return false;
    }
    m_GeometryShader = std::move(geometryShader);
    m_VertexShader = std::move(vertexShader);
    m_PixelShader = std::move(pixelShader);
    m_InputLayout = std::move(inputLayout);
    return true;
}
void Shader::SetGpu() const
{
    ID3D11DeviceContext* context = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        context = renderer->GetContext();
    }
    if (!context || !IsValid())
    {
        return;
    }
    context->VSSetShader(m_VertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_PixelShader.Get(), nullptr, 0);
    context->GSSetShader(m_GeometryShader.Get(), nullptr, 0);
    context->IASetInputLayout(m_InputLayout.Get());
}

void Shader::SetVertexGpu() const
{
    ID3D11DeviceContext* context = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        context = renderer->GetContext();
    }
    if (!context || !IsValid()) return;

    context->VSSetShader(m_VertexShader.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    context->IASetInputLayout(m_InputLayout.Get());
}
