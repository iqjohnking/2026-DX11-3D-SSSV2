#pragma once

#include <memory>

#include "ModelData.h"
#include "Texture.h"

// 一つの材質のパラメーターと、キャッシュから取得した共有画像を保持する。
// ファイルの読み込みや定数バッファの作成は担当しない。
class ModelMaterial final
{
public:
    void Create(const ModelMaterialData& source, const std::shared_ptr<Texture>& diffuseTexture);
    const MaterialData& GetParameters() const { return m_Parameters; }
    const std::shared_ptr<Texture>& GetDiffuseTexture() const { return m_DiffuseTexture; }
    void SetTextureGpu(UINT slot = 0) const;

private:
    MaterialData m_Parameters{};
    std::shared_ptr<Texture> m_DiffuseTexture;
};
