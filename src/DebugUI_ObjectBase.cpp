#include "DebugUI_ObjectBase.h"

#include <cmath>
#include <imgui.h>

#include "ObjectBase.h"

void DebugUI_ObjectBase::Draw(ObjectBase& object)
{
    ImGui::Text("ID: %llu", static_cast<unsigned long long>(object.GetId()));
    bool active = object.IsActive();
    if (ImGui::Checkbox("Active", &active))
        object.SetActive(active);

    Transform transform = object.GetTransform();
    DirectX::SimpleMath::Vector3 position = transform.GetPosition();
    DirectX::SimpleMath::Vector3 rotation = transform.GetRotation();
    rotation = {DirectX::XMConvertToDegrees(rotation.x), DirectX::XMConvertToDegrees(rotation.y),
        DirectX::XMConvertToDegrees(rotation.z)};
    DirectX::SimpleMath::Vector3 scale = transform.GetScale();
    bool changed = ImGui::DragFloat3("Position", &position.x, 0.05f);
    changed |= ImGui::DragFloat3("Rotation (deg)", &rotation.x, 0.5f);
    changed |= ImGui::DragFloat3(
        "Scale",
        &scale.x,
        0.01f,
        0.01f,
        1000.0f,
        "%.3f",
        ImGuiSliderFlags_AlwaysClamp);
    const auto finite = [](const DirectX::SimpleMath::Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    };
    if (changed && finite(position) && finite(rotation) && finite(scale))
    {
        transform.SetPosition(position);
        transform.SetRotation({DirectX::XMConvertToRadians(rotation.x), DirectX::XMConvertToRadians(rotation.y),
            DirectX::XMConvertToRadians(rotation.z)});
        transform.SetScale(scale);
        object.SetTransform(transform);
    }
}
