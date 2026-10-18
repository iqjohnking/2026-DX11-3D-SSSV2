#include "DebugUI_Objects.h"

#include <algorithm>
#include <string>
#include <typeinfo>
#include <imgui.h>
#include "ObjectManager.h"
#include "DebugUI_ObjectBase.h"
#include "DebugUI_StagePlatform.h"
#include "DebugUI_StageTerrainBase.h"
#include "DebugUI_LucianCharacter.h"
#include "DebugUI_TestModelObj.h"
#include "StagePlatform.h"
#include "StageGround.h"
#include "StageRamp.h"
#include "StageCylinder.h"
#include "LucianCharacter.h"
#include "TestModelObj.h"

namespace
{
    struct ObjectUIEntry
    {
        const char* Name;
        bool (*Matches)(const ObjectBase&);
        void (*Draw)(ObjectBase&);
    };

    template<typename T, void (*DrawFunction)(T&)>
    ObjectUIEntry MakeObjectUI(const char* name)
    {
        return {name,
            [](const ObjectBase& object) { return dynamic_cast<const T*>(&object) != nullptr; },
            [](ObjectBase& object) { DrawFunction(static_cast<T&>(object)); }};
    }

    void DrawStageGround(StageGround& ground)
    {
        ImGui::SeparatorText("Ground");
        ImGui::TextUnformatted("Original Size");
        DirectX::SimpleMath::Vector2 size(ground.GetWidth(), ground.GetDepth());
        if (ImGui::DragFloat2("Size (X/Z)", &size.x, 0.05f, 0.01f, 1000.0f, "%.3f",
                             ImGuiSliderFlags_AlwaysClamp))
        {
            std::string error;
            if (!ground.SetSize(size.x, size.y, error))
                ImGui::TextWrapped("%s", error.c_str());
        }
        DebugUI_StageTerrainBase::Draw(ground);
    }

    void DrawStageRamp(StageRamp& ramp)
    {
        ImGui::SeparatorText("Ramp");
        ImGui::TextUnformatted("Original Size");
        float width = ramp.GetWidth();
        float height = ramp.GetHeight();
        float bottomLength = ramp.GetBottomLength();
        float topLength = ramp.GetTopLength();
        float topPosition = ramp.GetTopPosition();
        bool changed = ImGui::DragFloat("Width", &width, 0.05f, 0.01f, 1000.0f, "%.3f",
                                        ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Height", &height, 0.05f, 0.01f, 1000.0f, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Bottom length", &bottomLength, 0.05f, 0.01f, 1000.0f, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        topLength = std::min(topLength, bottomLength);
        changed |= ImGui::DragFloat("Top length", &topLength, 0.05f, 0.01f, bottomLength, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Top position", &topPosition, 0.01f, 0.0f, 1.0f, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        if (changed)
        {
            std::string error;
            if (!ramp.SetSize(width, height, bottomLength, topLength, topPosition, error))
                ImGui::TextWrapped("%s", error.c_str());
        }
        DebugUI_StageTerrainBase::Draw(ramp);
    }

    void DrawStageCylinder(StageCylinder& cylinder)
    {
        ImGui::SeparatorText("Cylinder");
        ImGui::TextUnformatted("Original Size");
        float radius = cylinder.GetRadius();
        float height = cylinder.GetHeight();
        bool changed = ImGui::DragFloat("Radius", &radius, 0.05f, 0.01f, 1000.0f, "%.3f",
                                        ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat("Height", &height, 0.05f, 0.01f, 1000.0f, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        if (changed)
        {
            std::string error;
            if (!cylinder.SetSize(radius, height, error))
                ImGui::TextWrapped("%s", error.c_str());
        }
        DebugUI_StageTerrainBase::Draw(cylinder);
    }

    // 対応は型ごとに一度だけ定義する。場面内の各実体は登録しない。
    // 派生型を先に調べ、最後に共通の地形 UI へフォールバックする。
    const ObjectUIEntry kObjectUIs[]
    {
        MakeObjectUI<StagePlatform, DebugUI_StagePlatform::Draw>("StagePlatform"),
        MakeObjectUI<StageGround, DrawStageGround>("StageGround"),
        MakeObjectUI<StageRamp, DrawStageRamp>("StageRamp"),
        MakeObjectUI<StageCylinder, DrawStageCylinder>("StageCylinder"),
        MakeObjectUI<LucianCharacter, DebugUI_LucianCharacter::Draw>("LucianCharacter"),
        MakeObjectUI<TestModelObj, DebugUI_TestModelObj::Draw>("TestModelObj"),
        MakeObjectUI<StageTerrainBase, DebugUI_StageTerrainBase::Draw>("StageTerrainBase"),
    };

    const ObjectUIEntry* FindObjectUI(const ObjectBase& object)
    {
        for (const ObjectUIEntry& entry : kObjectUIs)
            if (entry.Matches(object))
                return &entry;
        return nullptr;
    }

    std::string GetObjectLabel(const ObjectBase& object)
    {
        const ObjectUIEntry* entry = FindObjectUI(object);
        std::string name = entry ? entry->Name : typeid(object).name();
        if (name.starts_with("class "))
            name.erase(0, 6);
        return name + " #" + std::to_string(object.GetId()) + (object.IsActive() ? "" : " [inactive]");
    }
}
void DebugUI_Objects::Draw(ObjectManager* collection, const char* sceneName, std::uint64_t& selectedObjectId)
{
    ImGui::SetNextWindowPos(ImVec2(12.0f, 330.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(480.0f, 360.0f), ImGuiCond_FirstUseEver);
    const bool expanded = ImGui::Begin("Objects (F3)", nullptr, ImGuiWindowFlags_NoSavedSettings);
    if (!expanded) { ImGui::End(); return; }
    ImGui::Text("Scene: %s", sceneName);
    if (!collection)
    {
        selectedObjectId = 0;
        ImGui::TextUnformatted("No scene.");
        ImGui::End();
        return;
    }
    ObjectManager& objects = *collection;
    ObjectBase* selected = objects.FindObject(selectedObjectId);
    if (!selected || selected->IsDestroyRequested())
    {
        selectedObjectId = 0;
        selected = nullptr;
    }
    const std::string preview = selected ? GetObjectLabel(*selected) : "Select an object...";
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##Object", preview.c_str()))
    {
        if (ImGui::Selectable("None", selectedObjectId == 0))
            selectedObjectId = 0;
        // 停用した物件も選べる。削除予約済みの物件は編集しない。
        for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
        {
            if (object->IsDestroyRequested())
                continue;
            const bool isSelected = object->GetId() == selectedObjectId;
            const std::string label = GetObjectLabel(*object);
            if (ImGui::Selectable(label.c_str(), isSelected))
                selectedObjectId = object->GetId();
            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    // 選択後に再検索し、この描画呼び出しの間だけ参照する。
    selected = objects.FindObject(selectedObjectId);
    if (!selected || selected->IsDestroyRequested())
    {
        selectedObjectId = 0;
        ImGui::TextUnformatted("Choose an object to edit.");
        ImGui::End();
        return;
    }
    const std::string id = std::to_string(selectedObjectId);
    ImGui::PushID(id.c_str());
    ImGui::SeparatorText("Object");
    DebugUI_ObjectBase::Draw(*selected);
    if (const ObjectUIEntry* entry = FindObjectUI(*selected))
        entry->Draw(*selected);
    ImGui::PopID();
    ImGui::End();
}
