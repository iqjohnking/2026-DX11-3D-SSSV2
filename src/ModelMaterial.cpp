#include "ModelMaterial.h"

#include "Renderer.h"

void ModelMaterial::Create(const ModelMaterialData& source,
    const std::shared_ptr<Texture>& diffuseTexture)
{
    m_Parameters = source.Parameters;
    m_DiffuseTexture = diffuseTexture;
    // 画像の参照があるだけでは有効にしない。GPU リソースの作成成功を確認する。
    m_Parameters.TextureEnable = m_DiffuseTexture && m_DiffuseTexture->IsLoaded();
}

void ModelMaterial::SetTextureGpu(UINT slot) const
{
    if (m_DiffuseTexture)
        m_DiffuseTexture->SetGpu(slot);
    else if (auto* context = Renderer::GetInstance()->GetContext())
    {
        // 画像がない材質では、前に描画した材質の画像を残さない。
        ID3D11ShaderResourceView* view = nullptr;
        context->PSSetShaderResources(slot, 1, &view);
    }
}
