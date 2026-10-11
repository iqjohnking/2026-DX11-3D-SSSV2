#include "DebugUI_StageTerrainBase.h"

#include <imgui.h>

#include "DebugUI_ModelAppearance.h"
#include "StageTerrainBase.h"

void DebugUI_StageTerrainBase::Draw(StageTerrainBase& terrain)
{
    ImGui::TextWrapped("Terrain uses Y rotation and positive scale. Cylinders use the same X/Z scale.");
    DebugUI_ModelAppearance::Draw(terrain.GetModelAppearance());
}
