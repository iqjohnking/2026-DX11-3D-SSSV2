#include "Tools/Debug/ImGui_MovementDebug.h"

#include <algorithm>
#include <fstream>
#include <string>

#include <imgui.h>

#include "Object/Character/CharacterMovementComponent.h"

#include "Tools/ImGui_ToolLayout.h"

using namespace DirectX::SimpleMath;

namespace
{
    using ImGui_MovementDebug::Events;
    using ImGui_MovementDebug::Frame;
    using ImGui_MovementDebug::Recording;
    using ImGui_MovementDebug::WallSource;

    const CharacterMovementComponent* s_Target = nullptr;
    bool s_IsWindowOpen = false;
    bool s_IsRecording = false;
    Recording s_Recording;
    // 窓に出す、最後に終わった更新の記録。
    Frame s_Shown;

    // ----- ログ -----
    // 空中と状態の変わり目を毎フレーム書き出す。起動してから最初に書く時に作り直す。
    void WriteLog(const Frame& frame, const Events& events, int frameNumber)
    {
        static std::ofstream s_Log;
        if (!s_Log.is_open())
        {
            s_Log.open("movement_debug.log", std::ios::trunc);
        }
        const auto state = [](bool isGrounded, bool isSteep) { return isGrounded ? "G" : isSteep ? "S" : "A"; };
        s_Log << frameNumber << " " << state(frame.WasGrounded, frame.WasOnSteepSlope) << "->"
            << state(frame.IsGrounded, frame.IsOnSteepSlope)
            << " pos " << frame.Position.x << " " << frame.Position.y << " " << frame.Position.z
            << " req " << frame.RequestedVelocity.x << " " << frame.RequestedVelocity.z
            << " moved " << frame.MovedVelocity.x << " " << frame.MovedVelocity.y << " " << frame.MovedVelocity.z
            << " vy " << frame.VelocityY
            << (frame.HasDoubleJumped ? " DOUBLEJUMP" : frame.HasJumped ? " JUMP" : "")
            << " center " << (frame.HasCenterSurface ? frame.CenterHeight : 0.0f) << "/" << frame.CenterNormalY
            << " hwall " << frame.HorizontalCapsuleWalls << "/" << frame.HorizontalSteepWalls
            << " n " << frame.HorizontalWallNormal.x << " " << frame.HorizontalWallNormal.y << " " << frame.HorizontalWallNormal.z
            << " vwall " << frame.VerticalWallPushes << " src " << static_cast<int>(frame.VerticalWallSource)
            << " n " << frame.VerticalWallNormal.x << " " << frame.VerticalWallNormal.y << " " << frame.VerticalWallNormal.z
            << " ceilTotal " << events.CeilingHits << " steepEntryTotal " << events.SteepEntries
            << " apex " << events.ApexY << " riseStart " << events.RiseStartY << "\n";
        s_Log.flush();
    }
}

// ===== 記録 =====

void ImGui_MovementDebug::SetTarget(const CharacterMovementComponent& movement)
{
    s_Target = &movement;
}

void ImGui_MovementDebug::BeginFrame(const CharacterMovementComponent& movement, float deltaTime)
{
    s_IsRecording = s_IsWindowOpen && &movement == s_Target && deltaTime > 0.0f;
    if (s_IsRecording)
    {
        s_Recording.Current = {};
    }
}

ImGui_MovementDebug::Recording* ImGui_MovementDebug::GetRecording()
{
    return s_IsRecording ? &s_Recording : nullptr;
}

void ImGui_MovementDebug::EndFrame()
{
    if (!s_IsRecording) return;

    s_IsRecording = false;
    const Frame& frame = s_Recording.Current;
    Events& events = s_Recording.Latest;

    // 上昇の始まりの高さと頂点の高さ。二段ジャンプは新しい上昇として測り直す。
    const bool wasRising = s_Shown.IsRising;
    if (frame.IsRising && (!wasRising || frame.HasJumped))
    {
        events.RiseStartY = frame.StartPosition.y;
        events.ApexY = frame.Position.y;
    }
    if (wasRising || frame.IsRising)
    {
        events.ApexY = std::max(events.ApexY, frame.Position.y);
    }

    static int s_FrameNumber = 0;
    ++s_FrameNumber;
    const bool isStateChanged = s_Shown.IsGrounded != frame.IsGrounded || s_Shown.IsOnSteepSlope != frame.IsOnSteepSlope;
    if (!frame.IsGrounded || isStateChanged || frame.HasJumped)
    {
        WriteLog(frame, events, s_FrameNumber);
    }
    s_Shown = frame;
}

// ===== 窓 =====

void ImGui_MovementDebug::Draw(bool& isOpen)
{
    s_IsWindowOpen = isOpen;
    if (!isOpen) return;

    const Frame& frame = s_Shown;
    const Events& events = s_Recording.Latest;
    const auto state = [](bool isGrounded, bool isSteep) { return isGrounded ? "Grounded" : isSteep ? "Steep" : "Air"; };
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::MovementDebug), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::TextDisabled("Player only. Airborne frames and state changes are also written to movement_debug.log.");
        ImGui::Text("State: %s -> %s", state(frame.WasGrounded, frame.WasOnSteepSlope), state(frame.IsGrounded, frame.IsOnSteepSlope));
        ImGui::Text("Requested XZ: %.2f, %.2f", frame.RequestedVelocity.x, frame.RequestedVelocity.z);
        ImGui::Text("Moved XYZ: %.2f, %.2f, %.2f", frame.MovedVelocity.x, frame.MovedVelocity.y, frame.MovedVelocity.z);
        ImGui::SeparatorText("Ground");
        ImGui::Text("Foot Y: %.3f", frame.Position.y);
        if (frame.HasCenterSurface)
        {
            ImGui::Text("Center surface: Y %.3f, normal Y %.3f (%s)", frame.CenterHeight, frame.CenterNormalY,
                frame.CenterNormalY >= CharacterMovementComponent::kWalkableNormalY ? "walkable" : "steep");
        }
        else
        {
            ImGui::Text("Center surface: none");
        }
        ImGui::Text("FindGround walkable: %s", frame.WalkableHeight ? std::to_string(*frame.WalkableHeight).c_str() : "-");
        ImGui::Text("FindGround steep: %s", frame.SteepHeight ? std::to_string(*frame.SteepHeight).c_str() : "-");
        ImGui::SeparatorText("Walls and steps");
        ImGui::Text("Horizontal wall (capsule / steep ray): %d / %d", frame.HorizontalCapsuleWalls, frame.HorizontalSteepWalls);
        ImGui::Text("  last normal %.2f, %.2f, %.2f  depth %.3f", frame.HorizontalWallNormal.x, frame.HorizontalWallNormal.y,
            frame.HorizontalWallNormal.z, frame.HorizontalWallDepth);
        ImGui::Text("Vertical wall push: %d (source %s)", frame.VerticalWallPushes,
            frame.VerticalWallSource == WallSource::Capsule ? "capsule" : frame.VerticalWallSource == WallSource::SteepRay ? "steep ray" : "-");
        ImGui::Text("  last normal %.2f, %.2f, %.2f  depth %.3f", frame.VerticalWallNormal.x, frame.VerticalWallNormal.y,
            frame.VerticalWallNormal.z, frame.VerticalWallDepth);
        ImGui::Text("Step ups: %d", frame.StepUps);
        ImGui::Text("Sloped ceiling reverts: %d (normal %.2f, %.2f, %.2f)", frame.CeilingReverts,
            frame.CeilingNormal.x, frame.CeilingNormal.y, frame.CeilingNormal.z);
        ImGui::Text("Ledge reverts: %d", frame.LedgeReverts);
        ImGui::SeparatorText("Air");
        ImGui::Text("Velocity Y: %.2f", frame.VelocityY);
        ImGui::Text("Last rise: start Y %.3f, apex Y %.3f (height %.3f)", events.RiseStartY, events.ApexY, events.ApexY - events.RiseStartY);
        ImGui::Text("Ceiling hits while rising: %d", events.CeilingHits);
        ImGui::Text("  last normal %.2f, %.2f, %.2f  velocity Y %.2f  foot Y %.3f", events.CeilingNormal.x, events.CeilingNormal.y,
            events.CeilingNormal.z, events.CeilingVelocityY, events.CeilingFootY);
        ImGui::Text("Steep slope entries from air: %d", events.SteepEntries);
        ImGui::Text("  last velocity Y %.2f  foot Y %.3f  normal Y %.3f", events.SteepEntryVelocityY, events.SteepEntryFootY,
            events.SteepEntryNormalY);
    }
    ImGui::End();
}
