#include "DebugManager.h"

#include <iterator>
#include <stdexcept>
#include <typeinfo>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "JsonFile.h"
#include "CollisionDebugDrawer.h"
#include "DebugUI_ObjectBase.h"
#include "DebugUI_StagePlatform.h"
#include "DebugUI_StageTerrainBase.h"
#include "DebugUI_LucianCharacter.h"
#include "DebugUI_TestModelObj.h"
#include "SceneManager.h"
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

    template<typename T, auto DrawFunction>
    ObjectUIEntry MakeObjectUI(const char* name)
    {
        return {name,
            [](const ObjectBase& object) { return dynamic_cast<const T*>(&object) != nullptr; },
            [](ObjectBase& object) { DrawFunction(static_cast<T&>(object)); }};
    }

    // 対応は型ごとに一度だけ定義する。場面内の各実体は登録しない。
    // 派生型を先に調べ、最後に共通の地形 UI へフォールバックする。
    const ObjectUIEntry kObjectUIs[]
    {
        MakeObjectUI<StagePlatform, DebugUI_StagePlatform::Draw>("StagePlatform"),
        MakeObjectUI<StageGround, DebugUI_StageTerrainBase::Draw>("StageGround"),
        MakeObjectUI<StageRamp, DebugUI_StageTerrainBase::Draw>("StageRamp"),
        MakeObjectUI<StageCylinder, DebugUI_StageTerrainBase::Draw>("StageCylinder"),
        MakeObjectUI<LucianCharacter, DebugUI_LucianCharacter::Draw>("LucianCharacter"),
        MakeObjectUI<TestModelObj, DebugUI_TestModelObj::Draw>("TestModelObj"),
        MakeObjectUI<StageTerrainBase, DebugUI_StageTerrainBase::Draw>("StageTerrainBase"),
    };

    const ObjectUIEntry* FindObjectUI(const ObjectBase& object)
    {
        for (const auto& entry : kObjectUIs)
            if (entry.Matches(object))
                return &entry;
        return nullptr;
    }

    std::string GetObjectLabel(const ObjectBase& object)
    {
        const auto* entry = FindObjectUI(object);
        std::string name = entry ? entry->Name : typeid(object).name();
        if (name.starts_with("class "))
            name.erase(0, 6);
        return name + " #" + std::to_string(object.GetId()) + (object.IsActive() ? "" : " [inactive]");
    }
}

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

void DebugManager::Draw(UINT width, UINT height, const std::string& adapterName, const char* sceneName)
{
    if (!m_Initialized)
        return;
    if (m_ShowPerformance)
    {
        ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(480.0f, 560.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowBgAlpha(0.85f);
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Debug (F3)", nullptr, flags))
        {
            ImGui::Text("Scene: %s", sceneName);
            if (ImGui::BeginTabBar("DebugPanels"))
            {
                if (ImGui::BeginTabItem("Performance"))
                {
                    ImGui::Text("FPS: %.1f", m_Fps);
                    ImGui::Text("Frame: %.3f ms", m_Performance.FrameSeconds * 1000.0f);
                    ImGui::Text("CPU update: %.3f ms", m_Performance.UpdateMilliseconds);
                    ImGui::Text("CPU render: %.3f ms", m_Performance.RenderMilliseconds);
                    ImGui::Text("Present / VSync: %.3f ms", m_Performance.PresentMilliseconds);
                    const char* viewModes[] = {"Off", "Colliders", "Normals"};
                    int viewMode = static_cast<int>(m_ViewMode);
                    if (ImGui::Combo("3D debug (F2)", &viewMode, viewModes, IM_ARRAYSIZE(viewModes)))
                        m_ViewMode = static_cast<ViewMode>(viewMode);
                    if (m_ViewMode == ViewMode::Colliders)
                        ImGui::TextUnformatted("Green: collision    Yellow: trigger");
                    if (m_ViewMode == ViewMode::Normals)
                    {
                        ImGui::SliderFloat("Normal length", &m_NormalDebugLength, 0.005f, 0.2f, "%.3f");
                        ImGui::TextUnformatted("Normals: cyan base -> yellow tip (world units)");
                    }
                    ImGui::Separator();
                    ImGui::Text("Window / back buffer: %u x %u", width, height);
                    ImGui::TextWrapped("GPU: %s", adapterName.c_str());
                    ImGui::TextWrapped("F1: camera mode    0: next scene    F11: window / borderless    F3: debug    F2: off / colliders / normals");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Objects"))
                {
                    DrawObjects();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            if (!m_CanSaveSettings)
                ImGui::TextUnformatted("Settings error: original JSON file is preserved.");
        }
        ImGui::End();
    }
    // 他の開発用 UI も、この Render より前に追加する。
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

void DebugManager::DrawObjects()
{
    auto* scene = SceneManager::GetInstance()->GetCurrentScene();
    if (!scene)
    {
        m_SelectedObjectId = 0;
        ImGui::TextUnformatted("No scene.");
        return;
    }
    auto& objects = scene->GetGameObjectCollection();
    auto* selected = objects.FindObject(m_SelectedObjectId);
    if (!selected || selected->IsDestroyRequested())
    {
        m_SelectedObjectId = 0;
        selected = nullptr;
    }
    const std::string preview = selected ? GetObjectLabel(*selected) : "Select an object...";
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##Object", preview.c_str()))
    {
        if (ImGui::Selectable("None", m_SelectedObjectId == 0))
            m_SelectedObjectId = 0;
        // 停用した物件も選べる。削除予約済みの物件は編集しない。
        for (const auto& object : objects.GetObjects())
        {
            if (object->IsDestroyRequested())
                continue;
            const bool isSelected = object->GetId() == m_SelectedObjectId;
            const std::string label = GetObjectLabel(*object);
            if (ImGui::Selectable(label.c_str(), isSelected))
                m_SelectedObjectId = object->GetId();
            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    // 選択後に再検索し、この描画呼び出しの間だけ参照する。
    selected = objects.FindObject(m_SelectedObjectId);
    if (!selected || selected->IsDestroyRequested())
    {
        m_SelectedObjectId = 0;
        ImGui::TextUnformatted("Choose an object to edit.");
        return;
    }
    const std::string id = std::to_string(m_SelectedObjectId);
    ImGui::PushID(id.c_str());
    ImGui::SeparatorText("Object");
    DebugUI_ObjectBase::Draw(*selected);
    if (const auto* entry = FindObjectUI(*selected))
        entry->Draw(*selected);
    ImGui::PopID();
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

void DebugManager::TogglePerformance()
{
    m_ShowPerformance = !m_ShowPerformance;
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

void DebugManager::DrawColliders(const GameObjectCollection& objects, const Camera& camera,
                                 UINT width, UINT height)
{
    if (m_Initialized && m_ViewMode == ViewMode::Colliders)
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
    m_ViewMode = ViewMode::Off;
    m_NormalDebugLength = 0.05f;
    m_Performance = {};
    m_Fps = 0.0f;
    m_SampleSeconds = 0.0f;
    m_SampleFrames = 0;
    m_SelectedObjectId = 0;
}
