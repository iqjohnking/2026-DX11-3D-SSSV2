#include "Scene/Stage/Area/StageAreaController.h"

namespace
{
    bool ContainsPosition(const BoundingBoxAABB& bounds, const DirectX::SimpleMath::Vector3& position)
    {
        return position.x >= bounds.Min.x && position.x <= bounds.Max.x &&
            position.y >= bounds.Min.y && position.y <= bounds.Max.y &&
            position.z >= bounds.Min.z && position.z <= bounds.Max.z;
    }

    bool IsPathRail(const StageAreaDefinition& area)
    {
        return area.MovementSettings.Mode == AreaMovementMode::Rail && !area.RailPathId.empty();
    }

    bool CanEnterArea(const SceneDefinition& definition, const StageAreaDefinition* previous,
        const StageAreaDefinition& next, bool isGrounded, bool isInitialSelection)
    {
        if (!next.IsGroundedEntryRequired || previous == &next) return true;

        // 初期配置と敵の着地点は直前の区画を持たない。
        if (!IsPathRail(next) || isInitialSelection) return isGrounded;
        if (!previous) return false;
        if (IsPathRail(*previous)) return previous->RailPathId == next.RailPathId;

        // 両端の乗り場は接地済みなら、そこからジャンプして乗ることもできる。
        const auto& points = definition.RailPaths.at(next.RailPathId);
        if (points.empty()) return false;
        if (!previous->IsGroundedEntryRequired && !isGrounded) return false;
        return ContainsPosition(previous->Bounds, points.front()) || ContainsPosition(previous->Bounds, points.back());
    }
}

// ===== 毎フレーム =====

std::optional<StageAreaSelection> StageAreaController::Update(
    const DirectX::SimpleMath::Vector3& playerPosition,
    const SceneDefinition& definition,
    bool isGrounded)
{
    const StageAreaDefinition* previous = nullptr;
    if (m_CurrentAreaIndex && *m_CurrentAreaIndex < definition.StageAreas.size())
    {
        previous = &definition.StageAreas[*m_CurrentAreaIndex];
    }
    std::optional<std::size_t> selected;
    for (std::size_t index = 0; index < definition.StageAreas.size(); ++index)
    {
        const StageAreaDefinition& area = definition.StageAreas[index];
        if (!ContainsPosition(area.Bounds, playerPosition)) continue;
        if (!CanEnterArea(definition, previous, area, isGrounded, !m_IsAreaSelected && !previous)) continue;

        // 同じ優先度では、定義順が後の区画を選ぶ。
        if (!selected || area.Priority >= definition.StageAreas[*selected].Priority)
        {
            selected = index;
        }
    }
    if (m_IsAreaSelected && selected == m_CurrentAreaIndex) return std::nullopt;

    m_CurrentAreaIndex = selected;
    m_IsAreaSelected = true;

    const StageAreaDefinition* area = (selected) ? &definition.StageAreas[*selected] : nullptr;
#if defined(_DEBUG)
    m_SelectedAreaId = area ? area->Id : std::string{};
#endif
    const std::string& cameraId = (area && !area->CameraProfileId.empty()) ?
        area->CameraProfileId : definition.DefaultCameraProfileId;
    const std::string& lightingId = (area && !area->LightingProfileId.empty()) ?
        area->LightingProfileId : definition.DefaultLightingProfileId;
    const std::string& environmentId = (area && !area->EnvironmentProfileId.empty()) ?
        area->EnvironmentProfileId : definition.DefaultEnvironmentProfileId;
    const float environmentSeconds = (area && area->EnvironmentBlendSeconds) ?
        *area->EnvironmentBlendSeconds : definition.EnvironmentBlendSeconds;
    // ID の存在は Loader で確認済み。更新中に定義を書き換えない。
    const float blendSeconds = (area && area->LightingBlendSeconds) ? *area->LightingBlendSeconds : definition.LightingBlendSeconds;
    StageAreaSelection selection{
        (area) ? area->MovementSettings : definition.DefaultMovementSettings,
        &definition.CameraProfiles.at(cameraId),
        definition.LightingProfiles.at(lightingId),
        blendSeconds,
        definition.EnvironmentProfiles.at(environmentId),
        environmentSeconds,
        (area && area->Weather) ? *area->Weather : definition.DefaultWeather};
    if (area && IsPathRail(*area))
    {
        selection.MovementSettings.RailPathPoints = definition.RailPaths.at(area->RailPathId);
    }
    return selection;
}

// ===== 終了 =====

void StageAreaController::Reset()
{
    m_CurrentAreaIndex.reset();
    m_IsAreaSelected = false;
#if defined(_DEBUG)
    m_SelectedAreaId.clear();
#endif
}

#if defined(_DEBUG)
// F3 の再適用では、飛び移り中のレールを新規進入と扱わない。
void StageAreaController::Refresh(const SceneDefinition& definition)
{
    m_IsAreaSelected = false;
    m_CurrentAreaIndex.reset();
    for (std::size_t index = 0; index < definition.StageAreas.size(); ++index)
    {
        if (definition.StageAreas[index].Id == m_SelectedAreaId)
        {
            m_CurrentAreaIndex = index;
            break;
        }
    }
}
#endif
