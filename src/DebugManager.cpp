#include "DebugManager.h"

#include <iterator>
#include <stdexcept>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "JsonFile.h"
#include "CollisionDebugDrawer.h"
#include "DebugUI_Performance.h"
#include "DebugUI_Objects.h"
#include "DebugUI_ShadowMapPass.h"
#include "DebugUI_Camera.h"
#include "DebugUI_Lighting.h"
#include "DebugUI_AnimationTransitions.h"
#include "DebugUI_Shader.h"
#include "SceneManager.h"
#include "ObjectManager.h"
#include "CameraManager.h"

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
    // レイアウトの自動保存と IME は使用せず、数値入力は ImGui に渡す。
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

void DebugManager::Draw(
    UINT width,
    UINT height,
    const std::string& adapterName,
    const char* sceneName,
    ShadowMapPass& shadowPass,
    Renderer& renderer)
{
    if (!m_Initialized) return;
    if (m_Visible)
    {
        DebugUI_Performance::Draw(
            m_Performance,
            m_Fps,
            m_ViewMode,
            m_NormalDebugLength,
            width,
            height,
            adapterName,
            m_CanSaveSettings);
        SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene();
        const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
        DebugUI_Objects::Draw(scene ? objects.get() : nullptr, sceneName, m_SelectedObjectId);
        DebugUI_ShadowMapPass::Draw(shadowPass, renderer, m_RenderingSettingsMessage);
        DebugUI_Camera::Draw(scene ? CameraManager::GetInstance().get() : nullptr);
        DebugUI_Shader::Draw(scene, m_SelectedObjectId);
        DebugUI_Lighting::Draw(scene);
    }
    DebugUI_AnimationTransitions::Draw(m_Visible ? m_SelectedObjectId : 0);
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

bool DebugManager::WantsKeyboardInput() const
{
    return IsVisible() && ImGui::GetIO().WantCaptureKeyboard;
}

bool DebugManager::WantsMouseInput() const
{
    return IsVisible() && ImGui::GetIO().WantCaptureMouse;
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

void DebugManager::ToggleVisible()
{
    m_Visible = !m_Visible;
}

void DebugManager::CycleDebugView()
{
    switch (m_ViewMode)
    {
    case ViewMode::Off: m_ViewMode = ViewMode::Colliders; break;
    case ViewMode::Colliders: m_ViewMode = ViewMode::Normals; break;
    case ViewMode::Normals: m_ViewMode = ViewMode::Off; break;
    }
}

void DebugManager::DrawColliders(
    const ObjectManager& objects,
    const Camera& camera,
    UINT width,
    UINT height)
{
    if (m_Initialized && m_ViewMode == ViewMode::Colliders)
        CollisionDebugDrawer::Draw(objects, camera, static_cast<float>(width), static_cast<float>(height));
}

void DebugManager::LoadSettings()
{
    m_Visible = true;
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
            const nlohmann::json settings = JsonFile::Load(m_SettingsPath);
            if (!settings.is_object())
                throw std::runtime_error("Debug settings must be a JSON object.");
            m_Visible = settings.value("visible", settings.value("showPerformance", true));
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
        nlohmann::json settings = std::filesystem::exists(m_SettingsPath) ? JsonFile::Load(m_SettingsPath) : nlohmann::json::object();
        if (!settings.is_object())
            throw std::runtime_error("Debug settings must be a JSON object.");
        settings["visible"] = m_Visible;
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
    m_ViewMode = ViewMode::Off;
    m_NormalDebugLength = 0.05f;
    m_Performance = {};
    m_Fps = 0.0f;
    m_SampleSeconds = 0.0f;
    m_SampleFrames = 0;
    m_SelectedObjectId = 0;
}
