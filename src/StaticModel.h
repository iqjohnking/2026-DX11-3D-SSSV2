#pragma once

#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>

#include "ModelData.h"
#include "ModelMaterial.h"
#include "MeshRenderer.h"

// 静的モデルのメッシュ、材質、共有画像を保持し、各メッシュの描画を順に呼び出す。
// GPU の頂点・インデックスバッファは MeshRenderer が管理する。
class StaticModel final
{
public:
    // 各材質の画像は ResourceManager が取得する。画像がない要素は nullptr。
    bool Create(const ModelData& source, const std::vector<std::shared_ptr<Texture>>& textures,
                std::string& error);
    void Draw(const DirectX::SimpleMath::Matrix& world) const;
    bool IsValid() const { return !m_Meshes.empty() && m_MaterialBuffer; }
    const std::vector<std::string>& GetWarnings() const { return m_Warnings; }
private:
    struct Mesh
    {
        MeshRenderer Renderer;
        unsigned int MaterialIndex = 0;
    };
    std::vector<Mesh> m_Meshes;
    std::vector<ModelMaterial> m_Materials;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MaterialBuffer;
    std::vector<std::string> m_Warnings;
};
