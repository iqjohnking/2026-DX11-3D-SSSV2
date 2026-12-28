#include "Tools/Debug/DebugManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <stdexcept>
#include <string>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "Camera/CameraManager.h"

#include "File/JsonFile.h"

#include "Object/Character/EnemyBase.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectManager.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Terrain/StageBuilding.h"
#include "Object/Terrain/StageGround.h"
#include "Object/Terrain/StageTerrainBase.h"

#include "Graphics/Device/Renderer.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/SceneManager.h"

#include "Tools/Debug/Gizmos/GizmoDrawer.h"
#include "Tools/Debug/Gizmos/ImGui_Gizmos.h"
#include "Tools/Debug/ImGui_CameraDebug.h"
#include "Tools/Debug/ImGui_LightingDebug.h"
#include "Tools/Debug/ImGui_SceneSwitcher.h"
#include "Tools/Debug/ImGui_Performance.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"
#include "Tools/ImGui_Tooltip.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
    // F2 で Collider を絞り込むための、持ち主の物件の種類。
    GizmoCategory GetObjectGizmoCategory(const ObjectBase& object)
    {
        if (dynamic_cast<const PlayableCharacterBase*>(&object)) return GizmoCategory::Player;
        if (dynamic_cast<const EnemyBase*>(&object)) return GizmoCategory::Enemies;
        if (dynamic_cast<const StageGround*>(&object)) return GizmoCategory::Ground;
        if (dynamic_cast<const StageTerrainBase*>(&object) || dynamic_cast<const StageBuilding*>(&object))
        {
            return GizmoCategory::Stage;
        }
        return GizmoCategory::OtherObjects;
    }

    // F2 の判定表示の色。種類で色を分け、無効な判定は薄く描いて「今は効いていない」ことを示す。
    ImU32 GetColliderGizmoColor(const Collider& collider)
    {
        int red = 0;
        int green = 255;
        int blue = 100;
        if (collider.IsTrigger())
        {
            red = 255;
            green = 220;
            blue = 0;
        }
        else if (collider.type == ColliderType::Hurtbox)
        {
            red = 80;
            green = 170;
            blue = 255;
        }
        else if (collider.type == ColliderType::Hitbox)
        {
            red = 255;
            green = 70;
            blue = 70;
        }
        else if (collider.type == ColliderType::Stage)
        {
            red = 170;
            green = 170;
            blue = 170;
        }
        const int alpha = collider.IsEnabled ? 255 : 60;
        return IM_COL32(red, green, blue, alpha);
    }

    // マウス説明を日本語で表示するため、既定フォントへ Windows の日本語フォントの字形を重ねる。
    // フォントがない環境では既定フォントだけで続ける。
    void AddJapaneseFont(ImGuiIO& io)
    {
        io.Fonts->AddFontDefault();
        ImGui_Tooltip::s_Font = nullptr;
        std::array<wchar_t, MAX_PATH> windowsDirectory{};
        const UINT length = GetWindowsDirectoryW(windowsDirectory.data(), static_cast<UINT>(windowsDirectory.size()));
        if (length == 0 || length >= windowsDirectory.size())
        {
            return;
        }
        const std::filesystem::path fontPath = std::filesystem::path(windowsDirectory.data()) / L"Fonts" / L"meiryo.ttc";
        std::error_code error;
        if (!std::filesystem::exists(fontPath, error))
        {
            return;
        }
        ImFontConfig config;
        config.MergeMode = true;
        config.PixelSnapH = true;
        const std::u8string utf8Path = fontPath.u8string();
        const std::string path(utf8Path.begin(), utf8Path.end());
        const ImWchar* japaneseRanges = io.Fonts->GetGlyphRangesJapanese();
        io.Fonts->AddFontFromFileTTF(path.c_str(), 13.0f, &config, japaneseRanges);
        ImGui_Tooltip::s_Font = io.Fonts->AddFontFromFileTTF(path.c_str(), 19.0f, nullptr, japaneseRanges);
    }

    // IK の探査線と接地点を共通の Gizmo 描画へ渡す。
    void DrawFootIK(const FootIK::DebugLegs& legs, const GizmoDrawer& drawer)
    {
        constexpr float kMarkerHalfSize = 0.035f;
        for (const FootIK::DebugLeg& leg : legs)
        {
            if (!leg.IsActive)
            {
                continue;
            }
            // 緑は補正済み、橙は面を検出したが補正なし、赤は面なし。
            ImU32 probeColor = IM_COL32(255, 80, 80, 255);
            if (leg.IsApplied)
            {
                probeColor = IM_COL32(80, 255, 80, 255);
            }
            else if (leg.IsSurfacePresent)
            {
                probeColor = IM_COL32(255, 160, 40, 255);
            }
            drawer.DrawLine(leg.ProbeStart, leg.ProbeEnd, probeColor);
            drawer.DrawCross(leg.SamplePoint, kMarkerHalfSize, IM_COL32(255, 220, 0, 255));
            if (leg.IsSurfacePresent)
            {
                constexpr ImU32 kSurfaceColor = IM_COL32(0, 220, 255, 255);
                drawer.DrawCross(leg.SurfacePoint, kMarkerHalfSize, kSurfaceColor);
                drawer.DrawLine(leg.SurfacePoint, leg.SurfacePoint + leg.SurfaceNormal * 0.15f, kSurfaceColor);
            }
            drawer.DrawCross(leg.CorrectedPoint, kMarkerHalfSize, IM_COL32(255, 255, 255, 255));
        }
    }
}

// ===== 準備 =====

std::shared_ptr<DebugManager> DebugManager::GetInstance()
{
    static std::shared_ptr<DebugManager> instance(new DebugManager());
    return instance;
}

bool DebugManager::Initialize(HWND window, ID3D11Device* device, ID3D11DeviceContext* context)
{
    if (m_IsInitialized)
    {
        return true;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // 配置は既存の JSON にまとめて保存する。独立した OS ウィンドウは使わない。
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.PlatformSetImeDataFn = nullptr;
    ImGui::StyleColorsDark();
    AddJapaneseFont(io);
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
    m_IsInitialized = true;
    LoadSettings();
    return true;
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

void DebugManager::SetGizmoSelected(GizmoCategory category, bool isSelected)
{
    const std::size_t index = static_cast<std::size_t>(category);
    if (index < m_GizmoSelected.size())
    {
        m_GizmoSelected[index] = isSelected;
    }
}

void DebugManager::SetNormalDebugLength(float length)
{
    if (std::isfinite(length))
    {
        m_NormalDebugLength = std::clamp(length, 0.005f, 0.2f);
    }
}

// ===== 毎フレーム =====

void DebugManager::BeginFrame()
{
    if (!m_IsInitialized) return;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
}

ImGui_ToolLayout::BarRequests DebugManager::DrawToolLayout(const ImGui_ToolLayout::EditorStatus& editor)
{
    if (!m_IsInitialized) return {};

    const ImGui_ToolLayout::BarRequests requests = ImGui_ToolLayout::Draw(m_IsVisible, editor, [this]
    {
        ImGui_SceneSwitcher::DrawMenu();
        ImGui_Gizmos::DrawMenu(*this);
    });
    ImGui_SceneSwitcher::DrawNextSceneConfirm();
    if (requests.IsToolsToggled)
    {
        ToggleVisible();
    }
    return requests;
}

void DebugManager::DrawContent(
    UINT width,
    UINT height,
    const std::string& adapterName,
    SceneEditor& editor,
    const ShadowMapPass& shadows)
{
    if (!m_IsInitialized) return;

    if (m_IsVisible)
    {
        ImGui_Performance::Draw(
            m_Performance,
            m_Fps,
            width,
            height,
            adapterName,
            m_CanSaveSettings);
        SceneBase* scene = nullptr;
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scene = scenes->GetCurrentScene();
        }
        std::shared_ptr<CameraManager> cameras;
        if (scene)
        {
            cameras = CameraManager::GetInstance();
        }
        ImGui_CameraDebug::Draw(cameras.get(), scene, editor);
        ImGui_LightingDebug::Draw(scene, editor);
        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (cameras && renderer)
        {
            m_DepthView.Draw(*renderer, cameras->GetRenderCamera(), shadows);
        }
    }
#if defined(_DEBUG)
    // shortcut: 稜線で止まる原因を調べる一時的な表示。原因が分かったら削除する。
    CharacterMovementComponent::DrawDebugWindow(ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::MovementDebug));
#endif
}

void DebugManager::DrawGizmos(const ObjectManager& objects, const BulletManager& bullets, const SceneEditor& editor,
    const SceneDefinitionApplier& definitionApplier, const Camera& camera, UINT width, UINT height)
{
    if (!m_IsInitialized || !m_IsGizmosVisible || width == 0 || height == 0) return;

    const GizmoDrawer drawer(camera, static_cast<float>(width), static_cast<float>(height));
    for (const std::shared_ptr<ObjectBase>& object : objects.GetObjects())
    {
        if (!object || !object->IsActive())
        {
            continue;
        }
        if (IsGizmoEnabled(GizmoCategory::FootIK))
        {
            const LucianCharacter* lucian = dynamic_cast<const LucianCharacter*>(object.get());
            if (lucian && lucian->IsAlive())
            {
                DrawFootIK(lucian->GetAnimationController().GetFootIKDebugLegs(), drawer);
            }
        }
        // 持ち主の種類が非表示なら、線の生成ごと省く。
        if (!IsGizmoSelected(GetObjectGizmoCategory(*object)))
        {
            continue;
        }
        for (const Collider& collider : object->GetColliders())
        {
            const bool isTrigger = collider.IsTrigger();
            const GizmoCategory category = isTrigger ? GizmoCategory::Triggers : GizmoCategory::Colliders;
            if (!collider.IsEnabled || !IsGizmoEnabled(category))
            {
                continue;
            }
            drawer.DrawCollider(collider, GetColliderGizmoColor(collider), 1.5f);
        }
    }
    if (IsGizmoSelected(GizmoCategory::Bullets) && IsGizmoEnabled(GizmoCategory::Colliders))
    {
        Collider hitbox;
        hitbox.type = ColliderType::Hitbox;
        hitbox.shape = ColliderShape::Sphere;
        for (const Bullet& bullet : bullets.GetBullets())
        {
            hitbox.sphere = {bullet.Pose.GetWorldPosition(), bullet.GetWorldRadius()};
            drawer.DrawCollider(hitbox, GetColliderGizmoColor(hitbox), 1.5f);
        }
    }
    if (!editor.HasDefinition()) return;

    const EditorSelection& selected = editor.GetSelection();
    const bool isSelectionVisible = editor.IsEnabled() || IsGizmoSelected(GizmoCategory::Selection);
    const StageAreaDefinition* selectedArea = nullptr;
    if (isSelectionVisible && selected.Type == EditorSelection::Kind::Area)
    {
        selectedArea = editor.GetDefinition().FindArea(selected.Id);
    }
    constexpr ImU32 kSelectionColor = IM_COL32(255, 210, 40, 255);
    constexpr float kSelectionThickness = 2.5f;
    const bool isAreaVisible = IsGizmoEnabled(GizmoCategory::AreaBounds);
    for (const StageAreaDefinition& area : editor.GetDefinition().StageAreas)
    {
        if (!isAreaVisible || &area == selectedArea)
        {
            continue;
        }
        drawer.DrawAABB(area.Bounds, IM_COL32(60, 190, 255, 160));
    }
    for (const auto& [id, points] : editor.GetDefinition().RailPaths)
    {
        const bool isHighlighted = selectedArea && selectedArea->RailPathId == id;
        if (!isAreaVisible && !isHighlighted)
        {
            continue;
        }
        const ImU32 color = isHighlighted ? kSelectionColor : IM_COL32(80, 220, 180, 255);
        for (std::size_t i = 1; i < points.size(); ++i)
        {
            drawer.DrawLine(points[i - 1], points[i], color);
        }
        Collider endpoint;
        endpoint.shape = ColliderShape::Sphere;
        endpoint.sphere = {points.front(), 0.25f};
        drawer.DrawCollider(endpoint, IM_COL32(80, 230, 120, 255));
        endpoint.sphere.Center = points.back();
        drawer.DrawCollider(endpoint, IM_COL32(255, 155, 70, 255));
    }
    // 選択中の枠は他の Gizmo より後に描き、線が重なっても見えるようにする。
    if (selectedArea)
    {
        drawer.DrawAABB(selectedArea->Bounds, kSelectionColor, kSelectionThickness);
    }
    if (!isSelectionVisible) return;
    for (const std::string& id : editor.GetSelectedObjectIds())
    {
        bool hasSelectionShape = false;
        const std::shared_ptr<ObjectBase> object = definitionApplier.FindObject(id);
        if (object)
        {
            object->SynchronizeInheritedTransform();
            for (const Collider& collider : object->GetColliders())
            {
                if (!ScenePlacementTool::IsSelectableCollider(collider)) continue;

                drawer.DrawCollider(collider, kSelectionColor, kSelectionThickness);
                hasSelectionShape = true;
            }
            if (!hasSelectionShape)
            {
                if (const std::optional<BoundingBoxOBB> bounds = ScenePlacementTool::GetModelSelectionBounds(*object))
                {
                    drawer.DrawOBB(*bounds, kSelectionColor, kSelectionThickness);
                    hasSelectionShape = true;
                }
            }
            // 建物の箱は building_colliders.json と同じ順に並ぶ。「建物番号-表の何個目」を出して手修正の対象を探せるようにする。
            if (const StageBuilding* building = dynamic_cast<const StageBuilding*>(object.get()))
            {
                const std::vector<Collider>& colliders = building->GetColliders();
                for (std::size_t i = 0; i < colliders.size(); ++i)
                {
                    const std::string label = std::to_string(building->GetModelIndex()) + "-" + std::to_string(i + 1);
                    drawer.DrawLabel(colliders[i].GetCenter(), label.c_str(), kSelectionColor);
                }
            }
        }

        if (!hasSelectionShape)
        {
            const SceneDefinition& definition = editor.GetDefinition();
            if (const SceneObjectDefinition* entry = definition.FindObject(id))
            {
                const Vector3 position = object ? object->GetWorldPosition() : definition.GetObjectWorldTransform(*entry).GetPosition();
                constexpr float kMarkerHalfSize = 0.2f;
                const Vector3 halfSize{kMarkerHalfSize, kMarkerHalfSize, kMarkerHalfSize};
                drawer.DrawAABB({position - halfSize, position + halfSize}, kSelectionColor, kSelectionThickness);
            }
        }
    }
}

// ===== 終了 =====

void DebugManager::EndFrame()
{
    if (!m_IsInitialized) return;

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    if (ImGui::GetIO().WantSaveIniSettings)
    {
        SaveSettings();
        ImGui::GetIO().WantSaveIniSettings = false;
    }
}

void DebugManager::Shutdown()
{
    ImGui_ParticleEffects::StopPreview();
    if (!m_IsInitialized)
    {
        return;
    }
    SaveSettings();
    m_DepthView.Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    m_IsInitialized = false;
    m_IsGizmosVisible = false;
    m_GizmoSelected = kDefaultGizmoSelected;
    m_NormalDebugLength = 0.05f;
    m_Performance = {};
    m_Fps = 0.0f;
    m_SampleSeconds = 0.0f;
    m_SampleFrames = 0;
}

// ===== 細部 =====

bool DebugManager::ProcessMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return m_IsInitialized && ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam) != 0;
}

bool DebugManager::IsKeyboardInputCaptured() const
{
    return IsVisible() && ImGui::GetIO().WantCaptureKeyboard;
}

bool DebugManager::IsMouseInputCaptured() const
{
    // F3 を閉じていても F1 の上端の列は出るため、表示中の窓の上なら常にマウスを渡さない。
    return m_IsInitialized && ImGui::GetIO().WantCaptureMouse;
}

void DebugManager::ToggleVisible()
{
    m_IsVisible = !m_IsVisible;
}

bool DebugManager::IsGizmoSelected(GizmoCategory category) const
{
    const std::size_t index = static_cast<std::size_t>(category);
    return index < m_GizmoSelected.size() && m_GizmoSelected[index];
}

bool DebugManager::IsGizmoEnabled(GizmoCategory category) const
{
    return m_IsInitialized && m_IsGizmosVisible && IsGizmoSelected(category);
}

void DebugManager::LoadSettings()
{
    m_IsVisible = true;
    m_CanSaveSettings = true;
    ImGui_ToolLayout::Load(nlohmann::json::object());
    try
    {
        // 作業ディレクトリに依存せず、実行ファイルの隣へ保存する。
        wchar_t executable[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
        if (!length || length >= std::size(executable))
        {
            throw std::runtime_error("Cannot locate executable.");
        }
        m_SettingsPath = std::filesystem::path(executable).parent_path() / L"config" / L"debug.json";
        if (std::filesystem::exists(m_SettingsPath))
        {
            const nlohmann::json settings = JsonFile::Load(m_SettingsPath);
            if (!settings.is_object())
            {
                throw std::runtime_error("Debug settings must be a JSON object.");
            }
            m_IsVisible = settings.value("visible", settings.value("showPerformance", true));
            ImGui_ToolLayout::Load(settings);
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
    {
        return;
    }
    try
    {
        // 既存の項目順を保ち、変更する鍵だけを書き換える。
        nlohmann::ordered_json settings = (std::filesystem::exists(m_SettingsPath)) ?
            JsonFile::LoadOrdered(m_SettingsPath) : nlohmann::ordered_json::object();
        if (!settings.is_object())
        {
            throw std::runtime_error("Debug settings must be a JSON object.");
        }
        settings["visible"] = m_IsVisible;
        ImGui_ToolLayout::Save(settings);
        JsonFile::Save(m_SettingsPath, settings);
    }
    catch (const std::exception&)
    {
        OutputDebugStringW(L"性能表示の JSON 設定を保存できませんでした。\n");
    }
}
