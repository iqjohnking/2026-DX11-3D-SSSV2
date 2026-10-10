#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <filesystem>
#include <memory>
#include <string>

class Camera;
class GameObjectCollection;

// すべて CPU 側の計測値。GPU の実行時間は含まない。
struct FramePerformance
{
    float FrameSeconds = 0.0f;
    float UpdateMilliseconds = 0.0f;
    float RenderMilliseconds = 0.0f;
    float PresentMilliseconds = 0.0f;
};

// ImGui の初期化、性能・Collider 表示、表示設定の保存を担当する。
class DebugManager final
{
public:
    static std::shared_ptr<DebugManager> GetInstance();
    ~DebugManager() = default;
    DebugManager(const DebugManager&) = delete;
    DebugManager& operator=(const DebugManager&) = delete;

    bool Initialize(HWND window, ID3D11Device* device, ID3D11DeviceContext* context);
    bool ProcessMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void BeginFrame();
    void Draw(UINT width, UINT height, const std::string& adapterName, const char* sceneName);
    void SetPerformance(const FramePerformance& performance);
    void TogglePerformance();
    void ToggleColliders();
    void DrawColliders(const GameObjectCollection& objects, const Camera& camera, UINT width, UINT height);
    void Shutdown();

private:
    DebugManager() = default;
    void LoadSettings();
    void SaveSettings();

    bool m_Initialized = false;
    bool m_ShowPerformance = true;
    bool m_ShowColliders = false;
    bool m_CanSaveSettings = true;
    std::filesystem::path m_SettingsPath;
    FramePerformance m_Performance{};
    float m_Fps = 0.0f;
    float m_SampleSeconds = 0.0f;
    unsigned int m_SampleFrames = 0;
};
