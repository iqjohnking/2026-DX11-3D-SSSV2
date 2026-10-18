#include "DebugUI_LucianCharacter.h"

#include <imgui.h>

#include "DebugUI_ModelAppearance.h"
#include "DebugUI_AnimationTransitions.h"
#include "LucianCharacter.h"

void DebugUI_LucianCharacter::Draw(LucianCharacter& character)
{
    ImGui::SeparatorText("Lucian");
    ImGui::Text("Health: %d / %d", character.GetHealth(), character.GetMaxHealth());
    const CharacterMovementComponent& movement = character.GetMovement();
    ImGui::Text("Grounded: %s", movement.IsGrounded() ? "Yes" : "No");
    const Vector3& velocity = movement.GetVelocity();
    ImGui::Text("Velocity: (%.3f, %.3f, %.3f)", velocity.x, velocity.y, velocity.z);
    const LucianAnimationController& animation = character.GetAnimationController();
    ImGui::Text("Action animation: %s (%.3f)", LucianAnimationController::GetStateName(animation.GetState()), animation.GetNormalizedTime());
    ImGui::Text(
        "Displayed animation: %s (%.3f)",
        LucianAnimationController::GetStateName(animation.GetDisplayState()),
        animation.GetDisplayNormalizedTime());
    if (ImGui::Button("Animation transition editor")) DebugUI_AnimationTransitions::Open();
    DebugUI_ModelAppearance::Draw(character.GetModelAppearance());
}
