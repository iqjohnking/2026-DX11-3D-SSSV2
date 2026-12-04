#pragma once

#include <array>
#include <vector>

#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Passes/FootprintSettings.h"
#include "Graphics/Passes/FullscreenPass.h"

class Renderer;

// 地面へ押す一つの凹み。位置はワールドの XZ。
struct FootprintStamp
{
    DirectX::SimpleMath::Vector2 Position;
    float Radius = 0.1f;
    float Strength = 1.0f;
};

// 玩家の周りの足跡を、凹み（R）と縁（G）の二通道の画像に覚える。
// 毎フレーム一度、中心の移動に合わせて画像をずらし、薄れさせ、新しい凹みを押す。地形の shader がこの画像で陰影を付ける。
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
    // ゲームの時間で薄れさせる。止まっている間は進めない。
    void AddElapsed(float seconds) { m_PendingSeconds += seconds; }
    // 場面切り替え。次の Update で画像を消す。
    void Clear();
    // center は覚えておく範囲の中心（玩家の足元）。描画先・表示範囲などは呼ぶ前の状態へ戻す。設定が無効なら何もしない。
    HRESULT Update(Renderer& renderer, const DirectX::SimpleMath::Vector3& center);
    // 表示を切ったときは前フレームの画像と範囲を外す。足跡自体は保持する。
    void Bind(Renderer& renderer, bool isDrawingEnabled) const;

private:
    static constexpr int kResolution = 1024;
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
};
