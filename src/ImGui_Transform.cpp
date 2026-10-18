#include "ImGui_Transform.h"

#include <cmath>
#include <imgui.h>
#include "Transform.h"

bool ImGui_Transform::Draw(Transform& transform, bool yawOnly, bool uniformXZ)
{
    DirectX::SimpleMath::Vector3 position = transform.GetPosition();
    DirectX::SimpleMath::Vector3 rotation = transform.GetRotation();
    rotation = {DirectX::XMConvertToDegrees(rotation.x), DirectX::XMConvertToDegrees(rotation.y),
        DirectX::XMConvertToDegrees(rotation.z)};
    DirectX::SimpleMath::Vector3 scale = transform.GetScale();
    bool changed = ImGui::DragFloat3("Position", &position.x, 0.05f);
    if (yawOnly) changed |= ImGui::DragFloat("Yaw (deg)", &rotation.y, 0.5f);
    else changed |= ImGui::DragFloat3("Rotation (deg)", &rotation.x, 0.5f);
    if (uniformXZ)
    {
        float values[] = {scale.x, scale.y};
        if (ImGui::DragFloat2("Scale (XZ / Y)", values, 0.01f, 0.01f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
        {
            scale = {values[0], values[1], values[0]};
            changed = true;
        }
    }
    else changed |= ImGui::DragFloat3("Scale", &scale.x, 0.01f, 0.01f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    const auto finite = [](const DirectX::SimpleMath::Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    };
    if (changed && finite(position) && finite(rotation) && finite(scale))
    {
        if (yawOnly) rotation.x = rotation.z = 0.0f;
        if (uniformXZ) scale.z = scale.x;
        transform.SetPosition(position);
        transform.SetRotation({DirectX::XMConvertToRadians(rotation.x), DirectX::XMConvertToRadians(rotation.y),
            DirectX::XMConvertToRadians(rotation.z)});
        transform.SetScale(scale);
        return true;
    }
    return false;
}
