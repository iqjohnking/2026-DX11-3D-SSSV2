#include "DebugUI_LucianCharacter.h"

#include <imgui.h>

#include "DebugUI_ModelAppearance.h"
#include "LucianCharacter.h"

void DebugUI_LucianCharacter::Draw(LucianCharacter& character)
{
    ImGui::SeparatorText("Lucian");
    ImGui::Text("Health: %d / %d", character.GetHealth(), character.GetMaxHealth());
    const auto& movement = character.GetMovement();
    ImGui::Text("Grounded: %s", movement.IsGrounded() ? "Yes" : "No");
    ImGui::Text("Vertical velocity: %.3f", movement.GetVerticalVelocity());
    const auto& animation = character.GetAnimationController();
    ImGui::Text("Animation: %s", LucianAnimationController::GetStateName(animation.GetState()));
    ImGui::Text("Animation progress: %.3f", animation.GetNormalizedTime());
    DebugUI_ModelAppearance::Draw(character.GetModelAppearance());
}
