#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

class Camera;
class ObjectManager;

// すべて CPU 側の計測値。GPU の実行時間は含まない。
struct FramePerformance
{
    float FrameSeconds = 0.0f;
    float UpdateMilliseconds = 0.0f;
    float RenderMilliseconds = 0.0f;
    float PresentMilliseconds = 0.0f;
};

// ImGui の寿命と F3 の表示を管理する。配置と編集処理は各 UI に委ねる。
class DebugManager final
{
public:
    enum class ViewMode { Off, Colliders, Normals };
    static std::shared_ptr<DebugManager> GetInstance();
    ~DebugManager() = default;
    DebugManager(const DebugManager&) = delete;
    DebugManager& operator=(const DebugManager&) = delete;

    bool Initialize(HWND window, ID3D11Device* device, ID3D11DeviceContext* context);
    bool ProcessMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void BeginFrame();
    void DrawContent(
        UINT width,
        UINT height,
        const std::string& adapterName);
    void EndFrame();
    void SetPerformance(const FramePerformance& performance);
    void ToggleVisible();
    bool IsVisible() const { return m_Initialized && m_Visible; }
    bool WantsKeyboardInput() const;
    bool WantsMouseInput() const;
    void CycleDebugView();
    bool IsNormalDebugEnabled() const { return m_Initialized && m_ViewMode == ViewMode::Normals; }
    float GetNormalDebugLength() const { return m_NormalDebugLength; }
    void DrawColliders(const ObjectManager& objects, const Camera& camera, UINT width, UINT height);
    void Shutdown();

private:
    DebugManager() = default;
    void LoadSettings();
    void SaveSettings();

    bool m_Initialized = false;
    bool m_Visible = true;
    ViewMode m_ViewMode = ViewMode::Off;
    float m_NormalDebugLength = 0.05f;
    bool m_CanSaveSettings = true;
    std::filesystem::path m_SettingsPath;
    FramePerformance m_Performance{};
    float m_Fps = 0.0f;
    float m_SampleSeconds = 0.0f;
    unsigned int m_SampleFrames = 0;
};
