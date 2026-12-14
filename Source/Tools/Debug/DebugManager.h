#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include "Tools/Debug/ImGui_DepthView.h"
#include "Tools/ImGui_ToolLayout.h"

class BulletManager;
class Camera;
class ObjectManager;
class SceneEditor;
class SceneDefinitionApplier;
class ShadowMapPass;

/// Player 以降は Collider と Trigger の表示を、持ち主の種類で絞り込む。
enum class GizmoCategory
{
    Colliders, Triggers, FootIK, AreaBounds, Selection, Normals, FootprintCoverage,
    Player, Enemies, Ground, Stage, Bullets, OtherObjects, Count
};

/// すべて CPU 側の計測値。GPU の実行時間は含まない。
struct FramePerformance
{
    float FrameSeconds = 0.0f;
    float UpdateMilliseconds = 0.0f;
    float RenderMilliseconds = 0.0f;
    float PresentMilliseconds = 0.0f;
};

/// ImGui の寿命と F3 の表示を管理する。配置と編集処理は各 UI に委ねる。
class DebugManager final
{
public:
    static std::shared_ptr<DebugManager> GetInstance();
    ~DebugManager() = default;
    DebugManager(const DebugManager&) = delete;
    DebugManager& operator=(const DebugManager&) = delete;

    bool Initialize(HWND window, ID3D11Device* device, ID3D11DeviceContext* context);
    bool ProcessMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    /// 初期化済みなら、ツールの表示状態にかかわらず ImGui のフレームを開始する。
    void BeginFrame();
    /// BeginFrame の後にツールバーを描く。F3 の表示切り替えはここで反映し、編集操作の要求は呼び出し側へ返す。
    ImGui_ToolLayout::BarRequests DrawToolLayout(const ImGui_ToolLayout::EditorStatus& editor);
    void DrawContent(
        UINT width,
        UINT height,
        const std::string& adapterName,
        SceneEditor& editor,
        const ShadowMapPass& shadows);
    void EndFrame();
    void SetPerformance(const FramePerformance& performance);
    void ToggleVisible();
    bool IsVisible() const { return m_IsInitialized && m_IsVisible; }
    bool IsKeyboardInputCaptured() const;
    bool IsMouseInputCaptured() const;
    void ToggleGizmos() { m_IsGizmosVisible = !m_IsGizmosVisible; }
    bool IsGizmosVisible() const { return m_IsGizmosVisible; }
    void SetGizmosVisible(bool isVisible) { m_IsGizmosVisible = isVisible; }
    /// 指定した分類が選ばれているかを返す。F2 の全体表示状態を含める場合は IsGizmoEnabled を使う。
    bool IsGizmoSelected(GizmoCategory category) const;
    void SetGizmoSelected(GizmoCategory category, bool isSelected);
    bool IsGizmoEnabled(GizmoCategory category) const;
    float GetNormalDebugLength() const { return m_NormalDebugLength; }
    void SetNormalDebugLength(float length);
    void DrawGizmos(const ObjectManager& objects, const BulletManager& bullets, const SceneEditor& editor,
        const SceneDefinitionApplier& definitionApplier, const Camera& camera, UINT width, UINT height);
    void Shutdown();

private:
    DebugManager() = default;
    void LoadSettings();
    void SaveSettings();

    bool m_IsInitialized = false;
    bool m_IsVisible = true;
    bool m_IsGizmosVisible = false;
    using GizmoSelection = std::array<bool, static_cast<std::size_t>(GizmoCategory::Count)>;
    // 地面は範囲が広く線が多いので、既定では表示しない。
    static constexpr GizmoSelection kDefaultGizmoSelected{
        true, true, true, true, true, false, true,
        true, true, false, true, true, true};
    GizmoSelection m_GizmoSelected = kDefaultGizmoSelected;
    float m_NormalDebugLength = 0.05f;
    bool m_CanSaveSettings = true;
    std::filesystem::path m_SettingsPath;
    FramePerformance m_Performance{};
    float m_Fps = 0.0f;
    float m_SampleSeconds = 0.0f;
    unsigned int m_SampleFrames = 0;
    ImGui_DepthView m_DepthView;
};
