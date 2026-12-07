#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <SimpleMath.h>

/// 一体分の最終姿勢を描画時だけアップロードする。CPU の Animator とは独立する。
class SkinningPalette final
{
public:
    bool Initialize(std::string& error);
    void Bind(const std::vector<DirectX::SimpleMath::Matrix>& matrices) const;
private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
};
