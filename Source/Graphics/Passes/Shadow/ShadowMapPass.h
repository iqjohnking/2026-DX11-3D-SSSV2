#pragma once

#include <array>
#include <functional>
#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include "Graphics/Passes/Shadow/ShadowSettings.h"

class Renderer;
class Camera;
struct DirectionalLightSettings;

/// Game が所有し、場面のカメラ・光源を呼出し中だけ借用する。影を落とす物の描画は呼び出し側から関数で受け取る。
/// 陰影の GPU 資源と設定を所有する。ImGui とファイル操作は含まない。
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
        float daylight,
        // 各段の視点を設定した後に呼ぶ。影を落とす物の DrawShadow を描く。
        const std::function<void()>& drawShadowCasters);
    void BindForLighting(Renderer& renderer, float daylight = 1.0f) const;
    const ShadowSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(Renderer& renderer, const ShadowSettings& settings);
    unsigned int GetResolution() const;
    // プレイヤー選択値。-1 は作者設定、0 は影なし、1/2/3 は ShadowQuality + 1。
    static constexpr int kPlayerQualityAuthored = -1;
    static constexpr int kPlayerQualityOff = 0;
    static int ToPlayerQuality(const ShadowSettings& settings);
    bool SetPlayerQuality(Renderer& renderer, int quality);
    int GetPlayerQuality() const { return m_PlayerQuality; }
    /// 作者設定へプレイヤー選択値を重ねた、実際に使う Enabled と Quality。
    ShadowSettings GetEffectiveSettings() const;
    static ShadowSettings SanitizeSettings(ShadowSettings settings);
#if defined(_DEBUG)
    // 深度表示用。このフレームに描いた段の配列と、各段の正射影の幅・奥行き（m）。
    bool IsReady() const { return m_IsReady; }
    ID3D11ShaderResourceView* GetDebugView() const { return m_View.Get(); }
    float GetDebugCascadeWidth(unsigned int cascade) const { return 2.0f / m_Cascades.Projections[cascade]._11; }
    float GetDebugCascadeDepthRange(unsigned int cascade) const { return 1.0f / m_Cascades.Projections[cascade]._33; }
#endif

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
    static ShadowQuality ResolveQuality(const ShadowSettings& authored, int playerQuality);
    bool EnsureResolution(Renderer& renderer, ShadowQuality quality);
    ShadowSettings m_Settings;
    int m_PlayerQuality = kPlayerQualityAuthored;
    CascadeData m_Cascades;
    bool m_IsReady = false;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_Texture;
    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, kCascadeCount> m_Targets;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_Depth;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_DepthShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ShadowBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_NormalBiasBuffer;
};
