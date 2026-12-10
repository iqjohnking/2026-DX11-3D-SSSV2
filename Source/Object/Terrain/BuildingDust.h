#pragma once

#include <memory>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>

#include "Object/Terrain/BuildingDustSettings.h"

class Texture;

/// 砂ぼこりの画像と定数バッファ。足場と建物が描画の直前に Bind する。
class BuildingDust final
{
public:
    bool Initialize(std::string& error);
    /// Initialize の前は何もしない。
    void SetSettings(const BuildingDustSettings& settings);
    void Bind() const;

private:
    std::shared_ptr<const Texture> m_SideTexture;
    std::shared_ptr<const Texture> m_TopTexture;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
};
