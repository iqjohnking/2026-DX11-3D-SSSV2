#pragma once

#include <memory>
#include "Graphics/Material/MaterialData.h"

struct ModelMaterialData;
struct ID3D11Buffer;
class Texture;


// 一つの材質のパラメーターと、キャッシュから取得した共有画像を保持する。
// ファイルの読み込みや定数バッファの作成は担当しない。
class ModelMaterial final
{
public:
    void Create(const ModelMaterialData& source, const std::shared_ptr<const Texture>& diffuseTexture);
    const MaterialData& GetParameters() const { return m_Parameters; }
    const std::shared_ptr<const Texture>& GetDiffuseTexture() const { return m_DiffuseTexture; }
    // 画像と TextureEnable を一緒に設定し、共有する既定材質は変更しない。
    void SetGpu(
        ID3D11Buffer* materialBuffer,
        const std::shared_ptr<const Texture>& textureOverride = nullptr,
        bool isTextureColorUsed = false) const;

private:
    MaterialData m_Parameters{};
    std::shared_ptr<const Texture> m_DiffuseTexture;
};
