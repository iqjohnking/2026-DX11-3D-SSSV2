#include "Tools/Editor/Scene/ImGui_Transform.h"

#include <cmath>

#include <imgui.h>

#include "Math/MathUtil.h"

#include "Object/Transform.h"

bool ImGui_Transform::Draw(Transform& transform, bool isYawOnly, ScaleMode scaleMode)
{
    DirectX::SimpleMath::Vector3 position = transform.GetPosition();
    DirectX::SimpleMath::Vector3 rotation = transform.GetRotation();
    rotation = {DirectX::XMConvertToDegrees(rotation.x), DirectX::XMConvertToDegrees(rotation.y),
        DirectX::XMConvertToDegrees(rotation.z)};
    DirectX::SimpleMath::Vector3 scale = transform.GetScale();
    bool isChanged = ImGui::DragFloat3("Position", &position.x, 0.05f);
    if (isYawOnly)
    {
        isChanged |= ImGui::DragFloat("Yaw (deg)", &rotation.y, 0.5f);
    }
    else
    {
        isChanged |= ImGui::DragFloat3("Rotation (deg)", &rotation.x, 0.5f);
    }
    if (scaleMode == ScaleMode::Uniform)
    {
        if (ImGui::DragFloat("Uniform scale", &scale.x, 0.01f, 0.01f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
        {
            scale.y = scale.z = scale.x;
            isChanged = true;
        }
    }
    else if (scaleMode == ScaleMode::UniformXZ)
    {
        float values[] = {scale.x, scale.y};
        if (ImGui::DragFloat2("Scale (XZ / Y)", values, 0.01f, 0.01f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
        {
            scale = {values[0], values[1], values[0]};
            isChanged = true;
        }
    }
    else
    {
        isChanged |= ImGui::DragFloat3("Scale", &scale.x, 0.01f, 0.01f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (isChanged && MathUtil::IsFinite(position) && MathUtil::IsFinite(rotation) && MathUtil::IsFinite(scale))
    {
        if (isYawOnly)
        {
            rotation.x = rotation.z = 0.0f;
        }
        if (scaleMode == ScaleMode::UniformXZ)
        {
            scale.z = scale.x;
        }
        transform.SetPosition(position);
        transform.SetRotation({DirectX::XMConvertToRadians(rotation.x), DirectX::XMConvertToRadians(rotation.y),
            DirectX::XMConvertToRadians(rotation.z)});
        transform.SetScale(scale);
        return true;
    }
    return false;
}
