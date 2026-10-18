#pragma once

#include <array>
#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include "ShadowSettings.h"

class Renderer;
class Camera;
class ObjectManager;
struct DirectionalLightSettings;

// Game が所有し、場面の相機・光源・物件を呼出し中だけ借用する。
// 陰影の GPU 資源と設定を所有する。ImGui とファイル操作は含まない。
class ShadowMapPass final
{
public:
    static constexpr unsigned int kCascadeCount = 3;
    ShadowMapPass() = default;
    ShadowMapPass(const ShadowMapPass&) = delete;
    ShadowMapPass& operator=(const ShadowMapPass&) = delete;
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    void Render(
        Renderer& renderer,
        const Camera& camera,
        const DirectionalLightSettings& light,
        ObjectManager& objects);
    void BindForLighting(Renderer& renderer) const;
    const ShadowSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(Renderer& renderer, const ShadowSettings& settings);
    unsigned int GetResolution() const;
    static ShadowSettings SanitizeSettings(ShadowSettings settings);

private:
    struct CascadeData
    {
        std::array<DirectX::SimpleMath::Matrix, kCascadeCount> Views{};
        std::array<DirectX::SimpleMath::Matrix, kCascadeCount> Projections{};
        std::array<float, kCascadeCount> WorldTexelSizes{};
        DirectX::SimpleMath::Vector4 SplitDepths{};
        DirectX::SimpleMath::Vector4 CameraDepthPlane{};
        float NearDepth = 0.1f;
    };
    CascadeData BuildCascades(
        const Camera& camera,
        const DirectX::SimpleMath::Vector3& direction,
        float aspectRatio) const;
    HRESULT CreateMaps(ID3D11Device* device, unsigned int resolution);
    ShadowSettings m_Settings;
    CascadeData m_Cascades;
    bool m_Ready = false;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_Texture;
    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, kCascadeCount> m_Targets;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_Depth;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_DepthShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ShadowBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_NormalBiasBuffer;
};
