#include "Scene/Stage/Area/StageAreaController.h"

// ===== 毎フレーム =====

std::optional<StageAreaSelection> StageAreaController::Update(
    const DirectX::SimpleMath::Vector3& playerPosition,
    const SceneDefinition& definition)
{
    std::optional<std::size_t> selected;
    for (std::size_t index = 0; index < definition.StageAreas.size(); ++index)
    {
        const StageAreaDefinition& area = definition.StageAreas[index];
        const BoundingBoxAABB& bounds = area.Bounds;
        const bool isContains = playerPosition.x >= bounds.Min.x && playerPosition.x <= bounds.Max.x &&
            playerPosition.y >= bounds.Min.y && playerPosition.y <= bounds.Max.y &&
            playerPosition.z >= bounds.Min.z && playerPosition.z <= bounds.Max.z;
        // 同じ優先度では、定義順が後の区画を選ぶ。
        if (isContains && (!selected || area.Priority >= definition.StageAreas[*selected].Priority))
        {
            selected = index;
        }
    }
    if (m_IsAreaSelected && selected == m_CurrentAreaIndex) return std::nullopt;

    m_CurrentAreaIndex = selected;
    m_IsAreaSelected = true;

    const StageAreaDefinition* area = (selected) ? &definition.StageAreas[*selected] : nullptr;
    const std::string& cameraId = (area && !area->CameraProfileId.empty()) ?
        area->CameraProfileId : definition.DefaultCameraProfileId;
    const std::string& lightingId = (area && !area->LightingProfileId.empty()) ?
        area->LightingProfileId : definition.DefaultLightingProfileId;
    // ID の存在は Loader で確認済み。更新中に定義を書き換えない。
    const float blendSeconds = (area && area->LightingBlendSeconds) ? *area->LightingBlendSeconds : definition.LightingBlendSeconds;
    StageAreaSelection selection{
        (area) ? area->MovementSettings : definition.DefaultMovementSettings,
        &definition.CameraProfiles.at(cameraId),
        definition.GetResolvedLighting(lightingId),
        blendSeconds,
        (area && area->Weather) ? *area->Weather : definition.DefaultWeather};
    if (area && selection.MovementSettings.Mode == AreaMovementMode::Rail && !area->RailPathId.empty())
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
}
