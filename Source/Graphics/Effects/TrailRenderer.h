#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>
#include "Graphics/Model/Vertex3D.h"

class Shader;
class Texture;

/// SwordTrailRefractionPS の定数バッファと同じ並び。一本の帯で共通の値。
struct TrailRefractionConstants
{
    float DistortionPixels = 0.0f;
    float BrightnessGain = 0.0f;
    float AddedLight = 0.0f;
    float Padding = 0.0f;
};
static_assert(sizeof(TrailRefractionConstants) == 16);
static_assert(offsetof(TrailRefractionConstants, BrightnessGain) == 4);
static_assert(offsetof(TrailRefractionConstants, AddedLight) == 8);

/// 頂点配列内の独立した一本。画像は Draw の間だけ借用する。
struct TrailDrawRange
{
    std::size_t Start = 0;
    std::size_t Count = 0;
    const Texture* Image = nullptr;
    bool IsAdditive = false;
    bool IsRefractive = false;
    TrailRefractionConstants Refraction;
};

/// CPU で作られた三角帯を描く。軌跡の記録や寿命は扱わない。
class TrailRenderer final
{
public:
    /// capacity は一度に描ける頂点数。通常描画と屈折描画に必要な資源を作り、失敗時は error に理由を入れる。
    bool Initialize(std::size_t capacity, const std::shared_ptr<const Shader>& shader,
        const std::shared_ptr<const Shader>& refractionShader, std::string& error);
    void Draw(std::span<const Vertex3D> vertices, std::span<const TrailDrawRange> ranges, const DirectX::SimpleMath::Matrix& world);
private:
    std::shared_ptr<const Shader> m_Shader;
    std::shared_ptr<const Shader> m_RefractionShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_VertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_RefractionBuffer;
    std::size_t m_VertexCapacity = 0;
};
