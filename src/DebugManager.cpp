#include "DebugManager.h"

#include <iterator>
#include <stdexcept>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "JsonFile.h"
#include "CollisionDebugDrawer.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

std::shared_ptr<DebugManager> DebugManager::GetInstance()
{
    static std::shared_ptr<DebugManager> instance(new DebugManager());
    return instance;
}

bool DebugManager::Initialize(HWND window, ID3D11Device* device, ID3D11DeviceContext* context)
{
    if (m_Initialized)
        return true;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // 性能表示にレイアウト保存や文字入力は必要ない。
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.PlatformSetImeDataFn = nullptr;
    ImGui::StyleColorsDark();
    if (!ImGui_ImplWin32_Init(window))
    {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplDX11_Init(device, context))
    {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }
    m_Initialized = true;
    LoadSettings();
    return true;
}

bool DebugManager::ProcessMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return m_Initialized && ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam) != 0;
}

void DebugManager::BeginFrame()
{
    if (!m_Initialized)
        return;
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
}

void DebugManager::Draw(UINT width, UINT height, const std::string& adapterName, const char* sceneName)
{
    if (!m_Initialized)
        return;
    if (m_ShowPerformance)
    {
        ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.85f);
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Performance", nullptr, flags))
        {
            ImGui::Text("Scene: %s", sceneName);
            ImGui::Text("FPS: %.1f", m_Fps);
            ImGui::Text("Frame: %.3f ms", m_Performance.FrameSeconds * 1000.0f);
            ImGui::Text("CPU update: %.3f ms", m_Performance.UpdateMilliseconds);
            ImGui::Text("CPU render: %.3f ms", m_Performance.RenderMilliseconds);
            ImGui::Text("Present / VSync: %.3f ms", m_Performance.PresentMilliseconds);
            ImGui::Checkbox("Colliders (F2)", &m_ShowColliders);
            if (m_ShowColliders) ImGui::TextUnformatted("Green: collision    Yellow: trigger");
            ImGui::Separator();
            ImGui::Text("Window / back buffer: %u x %u", width, height);
            ImGui::Text("GPU: %s", adapterName.c_str());
            ImGui::TextUnformatted("F1: camera mode    0: next scene    F11: window / borderless    F3: performance    F2: colliders");
            if (!m_CanSaveSettings)
                ImGui::TextUnformatted("Settings error: original JSON file is preserved.");
        }
        ImGui::End();
    }
    // 他の開発用 UI も、この Render より前に追加する。
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

void DebugManager::SetPerformance(const FramePerformance& performance)
{
    m_Performance = performance;
    m_SampleSeconds += performance.FrameSeconds;
    ++m_SampleFrames;
    if (m_SampleSeconds >= 0.5f)
    {
        m_Fps = static_cast<float>(m_SampleFrames) / m_SampleSeconds;
        m_SampleSeconds = 0.0f;
        m_SampleFrames = 0;
    }
}

void DebugManager::TogglePerformance()
{
    m_ShowPerformance = !m_ShowPerformance;
}

void DebugManager::ToggleColliders()
{
    m_ShowColliders = !m_ShowColliders;
}

void DebugManager::DrawColliders(const GameObjectCollection& objects, const Camera& camera,
                                 UINT width, UINT height)
{
    if (m_Initialized && m_ShowColliders)
        CollisionDebugDrawer::Draw(objects, camera, static_cast<float>(width), static_cast<float>(height));
}

void DebugManager::LoadSettings()
{
    m_ShowPerformance = true;
    m_CanSaveSettings = true;
    try
    {
        // 作業ディレクトリに依存せず、実行ファイルの隣へ保存する。
        wchar_t executable[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
        if (!length || length >= std::size(executable))
            throw std::runtime_error("Cannot locate executable.");
        m_SettingsPath = std::filesystem::path(executable).parent_path() / L"config" / L"debug.json";
        if (std::filesystem::exists(m_SettingsPath))
        {
            const auto settings = JsonFile::Load(m_SettingsPath);
            if (!settings.is_object())
                throw std::runtime_error("Debug settings must be a JSON object.");
            m_ShowPerformance = settings.value("showPerformance", true);
        }
    }
    catch (const std::exception&)
    {
        // 壊れた設定を初期値で上書きしない。
        m_CanSaveSettings = false;
        OutputDebugStringW(L"性能表示の JSON 設定を読み込めませんでした。既存ファイルを保持します。\n");
    }
}

void DebugManager::SaveSettings()
{
    if (!m_CanSaveSettings || m_SettingsPath.empty())
        return;
    try
    {
        auto settings = std::filesystem::exists(m_SettingsPath) ? JsonFile::Load(m_SettingsPath) : nlohmann::json::object();
        if (!settings.is_object())
            throw std::runtime_error("Debug settings must be a JSON object.");
        settings["showPerformance"] = m_ShowPerformance;
        JsonFile::Save(m_SettingsPath, settings);
    }
    catch (const std::exception&)
    {
        OutputDebugStringW(L"性能表示の JSON 設定を保存できませんでした。\n");
    }
}

void DebugManager::Shutdown()
{
    if (!m_Initialized)
        return;
    SaveSettings();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    m_Initialized = false;
    m_ShowColliders = false;
    m_Performance = {};
    m_Fps = 0.0f;
    m_SampleSeconds = 0.0f;
    m_SampleFrames = 0;
}
