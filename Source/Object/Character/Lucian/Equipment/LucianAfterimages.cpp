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
    float BezierCoordinate(float t, float first, float second)
    {
        const float remaining = 1.0f - t;
        return 3.0f * remaining * t * (remaining * first + t * second) + t * t * t;
    }

    float GetDistanceRatio(float time, const LucianAfterimageSettings& settings)
    {
        if (time <= 0.0f) return 0.0f;
        if (time >= 1.0f) return 1.0f;

        // 横軸が経過時間になる曲線上の位置を二分探索する。
        float low = 0.0f;
        float high = 1.0f;
        for (int step = 0; step < 24; ++step)
        {
            const float middle = (low + high) * 0.5f;
            if (BezierCoordinate(middle, settings.LaunchControl.x, settings.BrakeControl.x) < time)
            {
                low = middle;
            }
            else
            {
                high = middle;
            }
        }
        return BezierCoordinate((low + high) * 0.5f, settings.LaunchControl.y, settings.BrakeControl.y);
    }

    constexpr const char* kVertexShaderPath = "shader/SU_SkinningVS.cso";
    constexpr const char* kPixelShaderPath = "shader/AfterimagePS.cso";
}

// ===== 準備 =====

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

void LucianAfterimages::SetPose(const Matrix& modelWorld, const std::vector<Matrix>& bones, const OutlineSettings& outline)
{
    if (!m_IsPlaying) return;

    const bool isFlightFinished = m_ElapsedSeconds >= m_Settings.FlightSeconds;
    const float fadeStartSeconds = m_Settings.FlightSeconds + m_Settings.HoldSeconds;
    if (isFlightFinished && m_ElapsedSeconds < fadeStartSeconds && !m_Bones.empty()) return;

    // 消える間は姿勢だけを更新し、飛び終えたときの位置を保つ。
    Vector3 position = GetWorldPosition();
    if (!isFlightFinished)
    {
        position.y = modelWorld.Translation().y;
    }
    Matrix pose = modelWorld;
    pose.Translation(position);
    SetWorldPoseMatrix(pose);
    m_Bones = bones;
    m_Appearance.Outline = outline;
    m_Appearance.Outline.IsEnabled = true;
    m_Appearance.Outline.NearExpansion *= m_Settings.OutlineWidthScale;
    m_Appearance.Outline.FarExpansion *= m_Settings.OutlineWidthScale;
}

// ===== 開始 =====

void LucianAfterimages::Begin(const Matrix& modelWorld, const Vector3& forward)
{
    if (!m_Model || m_Settings.FlightSeconds <= 0.0f) return;

    const Vector3 right = Vector3::Up.Cross(forward);
    m_Directions = {forward, -forward, right, -right};
    if (const std::shared_ptr<const ObjectBase> parent = GetTransformParent())
    {
        const Matrix inverseParent = parent->GetWorldMatrix().Invert();
        for (Vector3& direction : m_Directions)
        {
            direction = Vector3::TransformNormal(direction, inverseParent);
        }
    }
    SetWorldPoseMatrix(modelWorld);
    m_Bones.clear();
    m_ElapsedSeconds = 0.0f;
    m_IsPlaying = true;
}

// ===== 毎フレーム =====

void LucianAfterimages::UpdateFrame(float, float realDeltaTime)
{
    if (!m_IsPlaying) return;

    m_ElapsedSeconds += realDeltaTime;
    if (m_ElapsedSeconds >= m_Settings.FlightSeconds + m_Settings.HoldSeconds + m_Settings.FadeSeconds)
    {
        m_IsPlaying = false;
    }
}

void LucianAfterimages::Draw()
{
    if (!m_IsPlaying || !m_Model || !m_Shader || m_Bones.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const float ratio = std::clamp(m_ElapsedSeconds / m_Settings.FlightSeconds, 0.0f, 1.0f);
    const float distance = m_Settings.Distance * GetDistanceRatio(ratio, m_Settings);
    const float fadeElapsed = m_ElapsedSeconds - (m_Settings.FlightSeconds + m_Settings.HoldSeconds);
    float alpha = m_Settings.StartAlpha;
    if (fadeElapsed > 0.0f && m_Settings.FadeSeconds > 0.0f)
    {
        alpha *= 1.0f - std::clamp(fadeElapsed / m_Settings.FadeSeconds, 0.0f, 1.0f);
    }
    // 面は設定の単色、外輪郭は設定色。どちらも同じ不透明度で淡くなる。主役本体の色には触れない。
    m_Appearance.Parameters.Tint = Vector4(m_Settings.BodyColor.x, m_Settings.BodyColor.y, m_Settings.BodyColor.z, alpha);
    m_Appearance.Outline.Color = Color(m_Settings.OutlineColor.x, m_Settings.OutlineColor.y, m_Settings.OutlineColor.z, 1.0f);

    ModelDrawSettings settings;
    settings.AlphaDither = renderer->GetDefaultAlphaDither();
    settings.IsDoubleSided = true;
    // 面が深度を書かないと、外輪郭（裏面を膨らませたもの）が面の上に重なり、全身が外輪郭色になる。
    // 面が深度を書けば、外輪郭は輪郭の縁だけが見える。描き終えたら半透明段階の既定（読み取りのみ）へ戻す。
    renderer->SetDepthMode(Renderer::DepthMode::ReadWrite);
    const Matrix baseWorld = GetWorldMatrix();
    const std::shared_ptr<const ObjectBase> parent = GetTransformParent();
    const Matrix parentWorld = parent ? parent->GetWorldMatrix() : Matrix::Identity;
    for (const Vector3& direction : m_Directions)
    {
        Matrix world = baseWorld;
        world.Translation(baseWorld.Translation() + Vector3::TransformNormal(direction * distance, parentWorld));
        ModelRenderer::Draw(*m_Model, *m_Shader, world, m_Appearance, settings, m_Palette, m_Bones);
    }
    renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
}
