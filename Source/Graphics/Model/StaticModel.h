#pragma once

#include <string>
#include <vector>
#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Model/ModelData.h"
#include "Graphics/Material/ModelMaterial.h"
#include "Graphics/Material/InstanceOverride.h"
#include "Graphics/Model/MeshRenderer.h"

class ModelAppearance;

/// 静的モデルのメッシュ、材質、共有画像を保持し、各メッシュの描画を順に呼び出す。
/// GPU の頂点・インデックスバッファは MeshRenderer が管理する。
class StaticModel final
{
public:
    /// 各材質の画像は ResourceManager が取得する。画像がない要素は nullptr。
    bool Create(
        const ModelData& source,
        const std::vector<std::shared_ptr<const Texture>>& textures,
        std::string& error);
    /// ワールドと外観は呼び出し元が渡す。Shader は呼び出し元で設定する。
    /// useTextureColor は画像がある材質だけ白を乗算し、画像本来の色を表示する。
    /// ponytail: 材質番号で画像だけを選ぶ。未指定の槽は既定画像を使う。
    void Draw(
        const DirectX::SimpleMath::Matrix& world,
        const InstanceOverride& instanceOverride,
        const std::vector<std::shared_ptr<const Texture>>& textureOverrides = {},
        bool isTextureColorUsed = false) const;
    /// 本体を先に描き、必要な場合だけ全メッシュの外輪郭を追加する。
    void Draw(
        const DirectX::SimpleMath::Matrix& world,
        const ModelAppearance& appearance,
        bool isTextureColorUsed = false) const;
    bool IsValid() const { return !m_Meshes.empty() && m_MaterialBuffer; }
    const std::vector<std::string>& GetWarnings() const { return m_Warnings; }
    int FindMaterialIndex(const std::string& name) const;
    const DirectX::SimpleMath::Vector3& GetLocalSize() const { return m_LocalSize; }
    /// 全頂点を囲む箱の中心（モデル座標）。
    const DirectX::SimpleMath::Vector3& GetLocalCenter() const { return m_LocalCenter; }
    void DrawGeometry(const DirectX::SimpleMath::Matrix& world) const;
private:
    struct Mesh
    {
        MeshRenderer Renderer;
        unsigned int MaterialIndex = 0;
    };
    std::vector<Mesh> m_Meshes;
    std::vector<ModelMaterial> m_Materials;
    std::vector<std::string> m_MaterialNames;
    DirectX::SimpleMath::Vector3 m_LocalSize{};
    DirectX::SimpleMath::Vector3 m_LocalCenter{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MaterialBuffer;
    std::vector<std::string> m_Warnings;
};
