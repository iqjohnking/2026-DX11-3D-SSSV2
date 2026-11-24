#include "Object/Character/Lucian/Equipment/LucianAfterimages.h"

#include <algorithm>
#include <atomic>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/ModelRenderer.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kVertexShaderPath = "shader/SU_SkinningVS.cso";
    constexpr const char* kPixelShaderPath = "shader/AfterimagePS.cso";
}

bool LucianAfterimages::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (cancelled.load()) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    return resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error, true) != nullptr;
}

bool LucianAfterimages::Initialize(std::shared_ptr<const SkinnedModel> model, const LucianAfterimageSettings& settings, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    m_Shader = resources->LoadShader(kVertexShaderPath, kPixelShaderPath, error, true);
    if (!m_Shader || !m_Palette.Initialize(error)) return false;

    m_Model = std::move(model);
    m_Settings = settings;
    return true;
}

void LucianAfterimages::Begin(const Matrix& modelWorld, const Vector3& forward)
{
    if (!m_Model || m_Settings.Seconds <= 0.0f) return;

    const Vector3 right = Vector3::Up.Cross(forward);
    m_Directions = {forward, -forward, right, -right};
    m_ModelWorld = modelWorld;
    m_Anchor = modelWorld.Translation();
    m_ElapsedSeconds = 0.0f;
    m_IsPlaying = true;
}

void LucianAfterimages::SetPose(const Matrix& modelWorld, const std::vector<Matrix>& bones, const OutlineSettings& outline)
{
    if (!m_IsPlaying) return;

    m_ModelWorld = modelWorld;
    m_Bones = bones;
    m_Appearance.Outline = outline;
    m_Appearance.Outline.IsEnabled = true;
    m_Appearance.Outline.NearExpansion *= m_Settings.OutlineWidthScale;
    m_Appearance.Outline.FarExpansion *= m_Settings.OutlineWidthScale;
}

void LucianAfterimages::Update(float deltaTime)
{
    if (!m_IsPlaying) return;

    m_ElapsedSeconds += deltaTime;
    if (m_ElapsedSeconds >= m_Settings.Seconds)
    {
        m_IsPlaying = false;
    }
}

void LucianAfterimages::Draw()
{
    if (!m_IsPlaying || !m_Model || !m_Shader || m_Bones.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const float ratio = std::clamp(m_ElapsedSeconds / m_Settings.Seconds, 0.0f, 1.0f);
    // 最初に勢いよく飛び出し、終わりへ向かって減速する。
    const float eased = 1.0f - (1.0f - ratio) * (1.0f - ratio);
    const float distance = m_Settings.Distance * eased;
    // 面は設定の単色、外輪郭は設定色。どちらも同じ不透明度で淡くなる。主役本体の色には触れない。
    m_Appearance.Parameters.Tint = Vector4(m_Settings.BodyColor.x, m_Settings.BodyColor.y, m_Settings.BodyColor.z, m_Settings.StartAlpha * (1.0f - ratio));
    m_Appearance.Outline.Color = Color(m_Settings.OutlineColor.x, m_Settings.OutlineColor.y, m_Settings.OutlineColor.z, 1.0f);

    ModelDrawSettings settings;
    settings.AlphaDither = renderer->GetDefaultAlphaDither();
    settings.IsDoubleSided = true;
    // 面が深度を書かないと、外輪郭（裏面を膨らませたもの）が面の上に重なり、全身が外輪郭色になる。
    // 面が深度を書けば、外輪郭は輪郭の縁だけが見える。描き終えたら半透明段階の既定（読み取りのみ）へ戻す。
    renderer->SetDepthMode(Renderer::DepthMode::ReadWrite);
    for (const Vector3& direction : m_Directions)
    {
        Matrix world = m_ModelWorld;
        world.Translation(Vector3(m_Anchor.x + direction.x * distance, m_ModelWorld.Translation().y, m_Anchor.z + direction.z * distance));
        ModelRenderer::Draw(*m_Model, *m_Shader, world, m_Appearance, settings, m_Palette, m_Bones);
    }
    renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
}
