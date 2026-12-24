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
#include "Camera/CameraInteractionSettings.h"
#include "Graphics/Bullets/BulletAppearance.h"
#include "Graphics/Bullets/BulletStyleSettings.h"

class Shader;

/// shader/BulletOrb.hlsli の BulletInstance と同じ 32 バイト。弾一発の描画情報。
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

/// 描く弾一発分の値。弾の持ち主が描画のたびに作って渡す。Appearance は描き終わるまで借りる。
struct BulletDrawItem
{
    const BulletAppearance* Appearance = nullptr;
    DirectX::SimpleMath::Vector3 Position{};
    // 球モデルだけが使う向き。
    DirectX::SimpleMath::Matrix Rotation;
    float Radius = 0.0f;
    CameraInteractionSettings CameraInteraction;
    float Intensity = 1.0f;
    float AnimationTime = 0.0f;
};

/// 弾の種類に応じてモデルを描き、光弾は重ね方ごとにまとめて描く。
/// 弾の移動や寿命は扱わない。
class BulletRenderer final
{
public:
    /// 複数の弾で共有できる球モデルとシェーダーを作る。失敗時は false を返し、error に理由を入れる。
    static bool CreateSphere(BulletAppearance& appearance, const DirectX::SimpleMath::Vector3& diffuse,
        const DirectX::SimpleMath::Vector3& emission, std::string& error);
    /// 種類ごとの色は初期化時に GPU へ送り、以後は変更しない。
    bool Initialize(const std::vector<BulletStyleSettings>& styles, std::string& error);
    void Shutdown();
    /// 球モデルと不透明な光弾を描き、深度を書き込む。
    void DrawOpaque(std::span<const BulletDrawItem> bullets);
    /// 加算と半透明の光弾を描く。通常の半透明は奥から手前へ並べる。
    void DrawTranslucent(std::span<const BulletDrawItem> bullets);

private:
    /// blendMode が一致する光弾を集め、同じ描画呼び出しにまとめる。
    void DrawOrbs(std::span<const BulletDrawItem> bullets, BulletBlendMode blendMode);
    /// 同じ重ね方の弾を一回で HDR 描画先へ描く。Alpha は奥から手前へ並べてから渡す。
    void Draw(std::span<const BulletInstanceData> instances, BulletBlendMode blendMode);

    std::vector<BulletInstanceData> m_Instances;
    // 足りない場合だけ、倍の容量でインスタンス配列を作り直す。
    bool EnsureCapacity(std::size_t count);
    std::shared_ptr<const Shader> m_Shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_StyleBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_InstanceBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_InstanceView;
    std::size_t m_Capacity = 0;
};
