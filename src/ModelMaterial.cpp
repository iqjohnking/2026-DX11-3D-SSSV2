#include "ModelMaterial.h"
#include "ModelData.h"
#include "Texture.h"

#include "Renderer.h"
#include "ShaderSlots.h"

void ModelMaterial::Create(
    const ModelMaterialData& source,
    const std::shared_ptr<const Texture>& diffuseTexture)
{
    m_Parameters = source.Parameters;
    m_DiffuseTexture = diffuseTexture;
    // 画像の参照があるだけでは有効にしない。GPU リソースの作成成功を確認する。
    m_Parameters.TextureEnable = m_DiffuseTexture && m_DiffuseTexture->IsLoaded();
}

void ModelMaterial::SetGpu(
    ID3D11Buffer* materialBuffer,
    const std::shared_ptr<const Texture>& textureOverride,
    bool useTextureColor) const
{
    ID3D11DeviceContext* context = Renderer::GetInstance()->GetContext();
    if (!context || !materialBuffer)
        return;
    // 空槽・未ロード画像は既定画像を使う。物件ごとの変更を共有データへ書き戻さない。
    const std::shared_ptr<const Texture>& texture = (textureOverride && textureOverride->IsLoaded()) ? textureOverride : m_DiffuseTexture;
    MaterialData parameters = m_Parameters;
    parameters.TextureEnable = texture && texture->IsLoaded();
    // V1 の Drone と同じく画像の色を使う。共有材質の Diffuse は書き換えない。
    if (useTextureColor && parameters.TextureEnable)
        parameters.Diffuse = DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f);
    context->UpdateSubresource(materialBuffer, 0, nullptr, &parameters, 0, 0);
    context->PSSetConstantBuffers(ShaderSlots::Material, 1, &materialBuffer);
    if (texture)
        texture->SetGpu(ShaderSlots::DiffuseTexture);
    else
    {
        // 既定画像もない場合、前の物件の画像を残さない。
        ID3D11ShaderResourceView* view = nullptr;
        context->PSSetShaderResources(ShaderSlots::DiffuseTexture, 1, &view);
    }
}
