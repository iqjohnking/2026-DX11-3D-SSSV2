#include "Object/Model/TestModelObj.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/StaticModel.h"

#include "Resource/ResourceManager.h"

namespace
{
    constexpr const char* kVertexShaderPath = "shader/SU_VS.cso";
    constexpr const char* kPixelShaderPath = "shader/SU_Toon_AlphaDitherPS.cso";
}

bool TestModelObj::Initialize(const std::string& modelPath, std::string& error)
{
    std::shared_ptr<ResourceManager> resourceManager = ResourceManager::GetInstance();
    if (!resourceManager)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const StaticModel> model = resourceManager->LoadModel(modelPath, error);
    if (!model)
    {
        return false;
    }
    std::shared_ptr<const Shader> shader = resourceManager->LoadShader(kVertexShaderPath, kPixelShaderPath, error);
    if (!shader)
    {
        return false;
    }
    // 両方を取得してから置き換え、失敗時は以前の描画資源を維持する。
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    return true;
}

void TestModelObj::Draw()
{
    if (!m_Shader || !m_Model)
    {
        return;
    }
    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->BindToonForDraw();
    renderer->BindObjectAlphaDither(m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    m_Model->Draw(GetTransform().GetWorldMatrix(), m_Appearance);
}

void TestModelObj::DrawShadow()
{
    if (!m_Shader || !m_Model) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    m_Model->DrawGeometry(GetTransform().GetWorldMatrix());
}
