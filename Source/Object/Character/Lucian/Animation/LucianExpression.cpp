#include "Object/Character/Lucian/Animation/LucianExpression.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Model/SkinnedModel.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"

// ===== 準備 =====

bool LucianExpression::Initialize(const SkinnedModel& model, std::string& error)
{
    m_Parts.clear();
    m_MorphNames.clear();
    const std::vector<SkinnedMeshData>& meshes = model.GetMeshes();
    for (std::size_t i = 0; i < meshes.size(); ++i)
    {
        if (meshes[i].MorphTargets.empty())
        {
            continue;
        }
        std::vector<std::string> names;
        std::vector<bool> isMouthShape;
        for (const MorphTargetData& morph : meshes[i].MorphTargets)
        {
            names.push_back(morph.Name);
            isMouthShape.push_back(IsMouthShape(morph.Name));
        }
        if (m_Parts.empty())
        {
            m_MorphNames = std::move(names);
        }
        else if (names != m_MorphNames)
        {
            error = "Lucian expression meshes must have the same morph targets: " + meshes[i].Name;
            return false;
        }
        Part part;
        part.MeshIndex = i;
        if (!part.Mesh.Initialize(meshes[i], std::move(isMouthShape), error)) return false;

        m_Parts.push_back(std::move(part));
    }
    if (m_Parts.empty())
    {
        error = "Lucian model has no morph targets for expressions.";
        return false;
    }
    m_StartWeights.assign(m_MorphNames.size(), 0.0f);
    m_TargetWeights = m_StartWeights;
    m_Weights = m_StartWeights;
    m_AppliedWeights = m_StartWeights;
    return true;
}

bool LucianExpression::ValidateSettings(const std::map<std::string, LucianExpressionSettings, std::less<>>& expressions, std::string& error) const
{
    for (const auto& [name, settings] : expressions)
    {
        for (const auto& [morph, weight] : settings.Weights)
        {
            if (std::find(m_MorphNames.begin(), m_MorphNames.end(), morph) == m_MorphNames.end())
            {
                error = "expressions." + name + ".weights." + morph + ": the model has no morph target with this name.";
                return false;
            }
        }
    }
    return true;
}

// ===== 開始 =====

void LucianExpression::Play(const LucianExpressionSettings& settings)
{
    StartBlend(MakeWeights(settings), settings.BlendInSeconds);
    m_BlendOutSeconds = settings.BlendOutSeconds;
    m_IsPlaying = true;
}

// ===== 毎フレーム =====

void LucianExpression::Update(float gameDeltaTime)
{
    m_BlendElapsedSeconds = std::min(m_BlendElapsedSeconds + gameDeltaTime, m_BlendSeconds);
    const float progress = (m_BlendSeconds > 0.0f) ? m_BlendElapsedSeconds / m_BlendSeconds : 1.0f;
    const float ratio = progress * progress * (3.0f - 2.0f * progress);
    for (std::size_t i = 0; i < m_Weights.size(); ++i)
    {
        m_Weights[i] = std::lerp(m_StartWeights[i], m_TargetWeights[i], ratio);
    }
#if defined(_DEBUG)
    if (m_IsPreviewShown) return;
#endif
    ApplyWeights(m_Weights);
}

void LucianExpression::AddMeshReplacements(std::vector<SkinnedMeshReplacement>& outReplacements) const
{
    for (const Part& part : m_Parts)
    {
        if (const MeshRenderer* mesh = part.Mesh.GetRenderMesh())
        {
            outReplacements.push_back({part.MeshIndex, mesh});
        }
    }
}

#if defined(_DEBUG)
void LucianExpression::ShowPreview(const LucianExpressionSettings& settings)
{
    m_IsPreviewShown = true;
    m_IsPreviewRequested = true;
    ApplyWeights(MakeWeights(settings));
}

void LucianExpression::StopUnusedPreview()
{
    if (std::exchange(m_IsPreviewRequested, false) || !m_IsPreviewShown) return;

    m_IsPreviewShown = false;
    ApplyWeights(m_Weights);
}
#endif

// ===== 終了 =====

void LucianExpression::Stop()
{
    // 通常状態の切り替えでも呼ばれるので、戻っている途中ならやり直さない。
    if (!m_IsPlaying) return;

    m_IsPlaying = false;
    StartBlend(std::vector<float>(m_MorphNames.size(), 0.0f), m_BlendOutSeconds);
}

// ===== 細部 =====

std::vector<float> LucianExpression::MakeWeights(const LucianExpressionSettings& settings) const
{
    std::vector<float> weights;
    for (const std::string& name : m_MorphNames)
    {
        const auto found = settings.Weights.find(name);
        weights.push_back((found != settings.Weights.end()) ? found->second : 0.0f);
    }
    return weights;
}

void LucianExpression::StartBlend(std::vector<float> targetWeights, float seconds)
{
    m_StartWeights = m_Weights;
    m_TargetWeights = std::move(targetWeights);
    m_BlendSeconds = seconds;
    m_BlendElapsedSeconds = 0.0f;
}

void LucianExpression::ApplyWeights(const std::vector<float>& weights)
{
    if (weights == m_AppliedWeights) return;

    bool isApplied = true;
    for (Part& part : m_Parts)
    {
        if (!part.Mesh.Update(weights))
        {
            isApplied = false;
        }
    }
    if (isApplied)
    {
        m_AppliedWeights = weights;
    }
    else
    {
        m_AppliedWeights.clear();
    }
}
