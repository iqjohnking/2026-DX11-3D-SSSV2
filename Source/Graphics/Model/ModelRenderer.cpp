#include "Graphics/Model/ModelRenderer.h"

#include "Graphics/Animation/SkinningPalette.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/AlphaDitherResolve.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Model/StaticModel.h"

ModelDrawSettings ModelRenderer::GetObjectDrawSettings(const CameraInteractionSettings& interaction, float cameraOpacity)
{
    ModelDrawSettings settings;
    settings.CameraOpacity = cameraOpacity;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        settings.AlphaDither = ResolveCameraDitherParams(interaction, renderer->GetDefaultAlphaDither());
    }
    return settings;
}

namespace
{
    // 通常は描画段階の Cull を使う。両面モデルを描く間だけ外し、描き終えたら呼ぶ前の状態へ戻す。
    class DoubleSidedScope final
    {
    public:
        DoubleSidedScope(Renderer& renderer, bool isDoubleSided)
        {
            if (!isDoubleSided || !renderer.GetContext()) return;

            m_Context = renderer.GetContext();
            m_Context->RSGetState(m_Previous.GetAddressOf());
            renderer.SetCullMode(D3D11_CULL_NONE);
        }
        ~DoubleSidedScope()
        {
            if (m_Context)
            {
                m_Context->RSSetState(m_Previous.Get());
            }
        }
        DoubleSidedScope(const DoubleSidedScope&) = delete;
        DoubleSidedScope& operator=(const DoubleSidedScope&) = delete;

    private:
        ID3D11DeviceContext* m_Context = nullptr;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_Previous;
    };

    void PrepareModel(Renderer& renderer, const Shader& shader, const ModelDrawSettings& settings)
    {
        shader.SetGpu();
        renderer.BindToonForDraw();
        renderer.BindAlphaDither(settings.AlphaDither, settings.CameraOpacity);
    }
}

void ModelRenderer::Draw(const StaticModel& model, const Shader& shader,
    const DirectX::SimpleMath::Matrix& world, const ModelAppearance& appearance, const ModelDrawSettings& settings)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const DoubleSidedScope doubleSided(*renderer, settings.IsDoubleSided);
    PrepareModel(*renderer, shader, settings);
    model.Draw(world, appearance, settings.IsTextureColorUsed);
}

void ModelRenderer::Draw(const SkinnedModel& model, const Shader& shader,
    const DirectX::SimpleMath::Matrix& world, const ModelAppearance& appearance, const ModelDrawSettings& settings,
    const SkinningPalette& palette, const std::vector<DirectX::SimpleMath::Matrix>& bones,
    std::span<const SkinnedMeshReplacement> replacements, const FaceSDFDrawData& face)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const DoubleSidedScope doubleSided(*renderer, settings.IsDoubleSided);
    PrepareModel(*renderer, shader, settings);
    if (const Texture* image = face.Image)
    {
        renderer->SetFaceSDF(face.Forward, face.Right, face.Up, true,
            face.ShadowOrigin, face.IsCastShadowEnabled, face.ShadowSampleOffset);
        image->SetGpu(ShaderSlots::FaceSDFTexture);
        if (face.Mask)
        {
            face.Mask->SetGpu(ShaderSlots::kFaceMaskTexture);
            if (ID3D11DeviceContext* context = renderer->GetContext())
            {
                ID3D11ShaderResourceView* mask = face.Mask->GetShaderResourceView();
                context->VSSetShaderResources(ShaderSlots::kFaceMaskTexture, 1, &mask);
            }
        }
    }
    palette.Bind(bones);
    model.Draw(world, appearance, replacements, face.OutlineScale);
    // 次の装備・オブジェクトに顔 SDF を残さない。
    renderer->BindToonForDraw();
}

void ModelRenderer::DrawShadow(const StaticModel& model, const Shader& shader, const DirectX::SimpleMath::Matrix& world)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->SetCullMode(D3D11_CULL_FRONT);
    shader.SetVertexGpu();
    model.DrawGeometry(world);
}

void ModelRenderer::DrawShadow(const SkinnedModel& model, const Shader& shader, const DirectX::SimpleMath::Matrix& world,
    const SkinningPalette& palette, const std::vector<DirectX::SimpleMath::Matrix>& bones,
    std::span<const SkinnedMeshReplacement> replacements, bool isDoubleSided)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->SetCullMode(isDoubleSided ? D3D11_CULL_NONE : D3D11_CULL_FRONT);
    shader.SetVertexGpu();
    palette.Bind(bones);
    model.DrawGeometry(world, replacements);
}

void ModelRenderer::DrawShadow(const StaticModel& model, const Shader& shader,
    const DirectX::SimpleMath::Matrix& world, const Texture& texture)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    Microsoft::WRL::ComPtr<ID3D11PixelShader> previousShader;
    context->PSGetShader(previousShader.GetAddressOf(), nullptr, nullptr);
    renderer->SetCullMode(D3D11_CULL_FRONT);
    renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Wrap);
    shader.SetGpu();
    texture.SetGpu();
    model.DrawGeometry(world);
    context->PSSetShader(previousShader.Get(), nullptr, 0);
}

void ModelRenderer::DrawCopies(const StaticModel& model, const Shader& shader,
    const DirectX::SimpleMath::Matrix& localTransform, std::span<const DirectX::SimpleMath::Matrix> poses,
    const ModelAppearance& appearance, const ModelDrawSettings& settings)
{
    if (poses.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const DoubleSidedScope doubleSided(*renderer, settings.IsDoubleSided);
    PrepareModel(*renderer, shader, settings);
    for (const DirectX::SimpleMath::Matrix& pose : poses)
    {
        model.Draw(localTransform * pose, appearance, settings.IsTextureColorUsed);
    }
}

void ModelRenderer::DrawCopiesShadow(const StaticModel& model, const Shader& shader,
    const DirectX::SimpleMath::Matrix& localTransform, std::span<const DirectX::SimpleMath::Matrix> poses)
{
    if (poses.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->SetCullMode(D3D11_CULL_FRONT);
    shader.SetVertexGpu();
    for (const DirectX::SimpleMath::Matrix& pose : poses)
    {
        model.DrawGeometry(localTransform * pose);
    }
}
