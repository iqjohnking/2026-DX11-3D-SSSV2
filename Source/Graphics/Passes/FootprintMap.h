#pragma once

#include <array>
#include <vector>

#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Passes/FootprintSettings.h"
#include "Graphics/Passes/FullscreenPass.h"

class Renderer;

/// 地面へ押す一つの凹み。位置はワールドの XZ。
struct FootprintStamp
{
    DirectX::SimpleMath::Vector2 Position;
    float Radius = 0.1f;
    float Strength = 1.0f;
};

/// 主役の周辺の足跡を、凹み（R）と縁（G）の二成分の画像に記録する。
/// 描画時の更新で中心に合わせて画像をずらし、経過したゲーム時間で薄めて新しい足跡を加える。地形のシェーダーが陰影に使う。
class FootprintMap final
{
public:
    void SetSettings(const FootprintSettings& settings) { m_Settings = settings; }
    const FootprintSettings& GetSettings() const { return m_Settings; }
    void AddStamp(const FootprintStamp& stamp)
    {
        if (m_Settings.IsEnabled)
        {
            m_Stamps.push_back(stamp);
        }
    }
    /// ゲームの時間で薄れさせる。止まっている間は進めない。
    void AddElapsed(float seconds) { m_PendingSeconds += seconds; }
    /// 場面切り替え。次の Update で画像を消す。
    void Clear();
    /// center の XZ を記録範囲の中心に使う。更新後は描画先とビューポート、ラスタライザーの状態を戻す。設定が無効なら何もしない。
    HRESULT Update(Renderer& renderer, const DirectX::SimpleMath::Vector3& center);
    /// 表示を切ったときは前フレームの画像と範囲を外す。足跡自体は保持する。
    void Bind(Renderer& renderer, bool isDrawingEnabled) const;

#if defined(_DEBUG)
    void SetDebugCoverageVisible(bool isVisible) { m_IsDebugCoverageVisible = isVisible; }
    unsigned int GetDebugUpdateCount() const { return m_DebugUpdateCount; }
    int GetDebugCurrentIndex() const { return m_Current; }
    ID3D11ShaderResourceView* GetDebugTexture(int index) const { return m_Views[index].Get(); }
#endif

private:
    static constexpr int kResolution = 512;
    // 一回の更新で押す凹みの上限。HLSL の Stamps[32] と同じ。残りは次のフレームへ回す。
    static constexpr int kMaxStampsPerUpdate = 32;
    HRESULT EnsureResources(Renderer& renderer);

    FootprintSettings m_Settings;
    std::vector<FootprintStamp> m_Stamps;
    float m_PendingSeconds = 0.0f;
    bool m_IsClearPending = true;
    bool m_HasCenter = false;
    int m_CenterX = 0;
    int m_CenterZ = 0;
    FullscreenPass m_Pass;
    bool m_IsReady = false;
    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, 2> m_Targets;
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 2> m_Views;
    int m_Current = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_TerrainBuffer;
#if defined(_DEBUG)
    unsigned int m_DebugUpdateCount = 0;
    bool m_IsDebugCoverageVisible = false;
#endif
};
