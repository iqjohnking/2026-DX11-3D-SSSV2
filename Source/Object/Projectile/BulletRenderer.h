#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>
#include <SimpleMath.h>
#include "Object/Projectile/Definition/BulletStyleSettings.h"

class Shader;

// shader/BulletOrb.hlsli の BulletInstance と同じ 32 バイト。弾一発の描画情報。
struct BulletInstanceData
{
    DirectX::SimpleMath::Vector3 Position;
    float Radius = 0.0f;
    std::uint32_t StyleIndex = 0;
    float Intensity = 1.0f;
    // 模様の流れに使う秒数。
    float AnimationTime = 0.0f;
    float Padding = 0.0f;
};
static_assert(sizeof(BulletInstanceData) == 32);

// 弾の外見を描く。頂点バッファを使わず、インスタンス配列から鏡頭へ向く四角形を一回の描画命令で描く。
// 弾の移動や寿命は扱わない。
class BulletRenderer final
{
public:
    // 種類ごとの色は初期化時に GPU へ送り、以後は変更しない。
    bool Initialize(const std::vector<BulletStyleSettings>& styles, std::string& error);
    void Shutdown();
    // 同じ重ね方の弾を一回で HDR 描画先へ描く。Alpha は呼び出し側が奥から手前へ並べておく。
    void Draw(std::span<const BulletInstanceData> instances, BulletBlendMode blendMode);

private:
    // 足りない場合だけ、倍の容量でインスタンス配列を作り直す。
    bool EnsureCapacity(std::size_t count);
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_StyleBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_InstanceBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_InstanceView;
    std::size_t m_Capacity = 0;
};
