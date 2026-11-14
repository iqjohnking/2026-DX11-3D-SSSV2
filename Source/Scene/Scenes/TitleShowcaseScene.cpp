#include "Scene/Scenes/TitleShowcaseScene.h"

#include <algorithm>
#include <cmath>
#include "Camera/CameraManager.h"
#include "Collision/CollisionSystem.h"
#include "Core/Game.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Device/Renderer.h"
#include "Input/InputActions.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/PlayerGroundIndicator.h"
#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"
#include "Object/ObjectManager.h"
#include "Object/Terrain/StageTerrainBase.h"
#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneManager.h"
#include "Scene/Scenes/TitleShowcaseSettingsLoader.h"

using namespace DirectX::SimpleMath;

bool TitleShowcaseScene::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (!TitleShowcaseSettingsLoader::Load(m_Settings, error)) return false;
    if (!SceneDefinitionLoader::Load(m_Settings.StagePath, m_Definition, error)) return false;
    if (!SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error)) return false;
    m_GroundIndicatorTexture = PlayerGroundIndicator::LoadCircleTexture(error);
    return m_GroundIndicatorTexture && !cancelled.load();
}

bool TitleShowcaseScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error)) return false;
    SceneDefinitionApplier& applier = game.GetSceneDefinitionApplier();
    if (!applier.CreateObjects(game, m_Definition, m_GroundIndicatorTexture, error)) return false;
    m_GroundIndicatorTexture.reset();
    const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(applier.GetPlayer());
    if (!player)
    {
        error = m_Settings.StagePath + ".playerId: Title requires Lucian.";
        return false;
    }
    m_Player = player;
    m_InitialTransform = player->GetTransform();
    player->GetModelAppearance().Outline = m_Settings.Outline;
    player->SetEquipmentOutlines(m_Settings.Outline, m_Settings.Outline);
    player->SetFaceSDFEnabled(false);
    CameraInteractionSettings interaction{false, false, false, false};
    if (CameraInteractionState* state = player->GetCameraInteractionState())
    {
        state->SetSettings(interaction);
    }
    // 地面は接地計算だけに残す。足元表示は演出中に更新せず、初期の非表示を保つ。
    for (const SceneObjectDefinition& definition : m_Definition.Objects)
    {
        const std::shared_ptr<StageTerrainBase> terrain = std::dynamic_pointer_cast<StageTerrainBase>(applier.FindObject(definition.Id));
        if (terrain)
        {
            terrain->GetModelAppearance().Parameters.Tint.w = 0.0f;
        }
    }
    for (const std::shared_ptr<ObjectBase>& object : game.GetObjectManager().GetObjects())
    {
        if (dynamic_cast<LucianSwordTrail*>(object.get()) || dynamic_cast<PlayerGroundIndicator*>(object.get()))
        {
            object->SetActive(false);
        }
    }
    DirectionalLightSettings& light = GetDirectionalLight();
    light.Ambient = Color(0.0f, 0.0f, 0.0f, 1.0f);
    light.Direction = Vector4(m_Settings.LightDirection.x, m_Settings.LightDirection.y, m_Settings.LightDirection.z, 0.0f);
    Vector3 lightDirection = m_Settings.LightDirection;
    lightDirection.Normalize();
    m_LightYawRadians = std::atan2(lightDirection.x, lightDirection.z);
    m_LightPitchRadians = std::asin(std::clamp(-lightDirection.y, -1.0f, 1.0f));
    m_PaletteIndex = static_cast<std::size_t>(m_Settings.InitialPaletteIndex);
    ToonSettings& toon = GetToonSettings();
    toon.BodyToon.ShadowThreshold = m_Settings.ShadowThreshold;
    toon.BodyToon.IsTwoToneEnabled = 1.0f;
    toon.FaceToon = toon.BodyToon;
    ApplyPalette();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras)
    {
        error = "CameraManager is unavailable.";
        return false;
    }
    if (!cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(m_Settings.FieldOfViewDegrees), m_Definition.NearPlane, m_Definition.FarPlane))
    {
        error = m_Settings.StagePath + ".camera: invalid perspective.";
        return false;
    }
    if (!InitializeBackground(m_Settings.OverlayTexture, error)) return false;
    if (!m_OpeningOverlay.Initialize(error)) return false;
    m_OpeningElapsedSeconds = 0.0f;
    if (!game.PlayBackgroundMusic(m_Settings.BackgroundMusic))
    {
        error = "Title background music could not be started.";
        return false;
    }
    std::random_device random;
    m_Random.seed(random());
    BeginPerformance(*player);
    UpdateCamera(*player, 0.0f);
    return true;
}

void TitleShowcaseScene::Update(Game& game, float deltaTime)
{
    SceneBase::Update(game, deltaTime);
    m_OpeningElapsedSeconds = std::min(m_OpeningElapsedSeconds + deltaTime, m_Settings.OpeningFadeInSeconds);
    if (const std::shared_ptr<InputActions> input = InputActions::GetInstance())
    {
        UpdateLighting(*input, deltaTime);
        if (input->IsPressed(InputAction::Quit))
        {
            game.RequestExit();
            return;
        }
        if (input->IsPressed(InputAction::StartGame))
        {
            if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
            {
                scenes->ChangeScene(SceneName::GAME);
            }
        }
    }
}

void TitleShowcaseScene::UpdateLighting(const InputActions& input, float realDeltaTime)
{
    // I/K は上下、J/L は左右。カメラや実時間の演出速度は変えない。
    const Vector3 look = input.GetValue(InputAction::CameraLook, false);
    const float radiansPerSecond = DirectX::XMConvertToRadians(m_Settings.LightRotationDegreesPerSecond);
    m_LightYawRadians = std::fmod(m_LightYawRadians + look.x * radiansPerSecond * realDeltaTime, DirectX::XM_2PI);
    m_LightPitchRadians = std::clamp(m_LightPitchRadians + look.y * radiansPerSecond * realDeltaTime,
        -DirectX::XM_PIDIV2, DirectX::XM_PIDIV2);
    const float horizontal = std::cos(m_LightPitchRadians);
    GetDirectionalLight().Direction = Vector4(std::sin(m_LightYawRadians) * horizontal,
        -std::sin(m_LightPitchRadians), std::cos(m_LightYawRadians) * horizontal, 0.0f);

    const bool isPreviousPressed = input.IsPressed(InputAction::MenuPreviousPage);
    const bool isNextPressed = input.IsPressed(InputAction::MenuNextPage);
    if (isPreviousPressed == isNextPressed) return;

    const std::size_t count = m_Settings.Palettes.size();
    if (isPreviousPressed)
    {
        m_PaletteIndex = (m_PaletteIndex + count - 1) % count;
    }
    else
    {
        m_PaletteIndex = (m_PaletteIndex + 1) % count;
    }
    ApplyPalette();
}

void TitleShowcaseScene::ApplyPalette()
{
    const TitleShowcaseSettings::Palette& palette = m_Settings.Palettes[m_PaletteIndex];
    GetDirectionalLight().Diffuse = ColorSpace::SrgbToLinear(palette.LightColor);
    ToonSettings& toon = GetToonSettings();
    toon.BodyToon.ShadowColor = ColorSpace::SrgbToLinear(palette.ShadowColor);
    toon.FaceToon.ShadowColor = toon.BodyToon.ShadowColor;
    if (const std::shared_ptr<LucianCharacter> player = m_Player.lock())
    {
        OutlineSettings outline = m_Settings.Outline;
        outline.Color = ColorSpace::SrgbToLinear(palette.OutlineColor);
        player->GetModelAppearance().Outline = outline;
        player->SetEquipmentOutlines(outline, outline);
    }
}

void TitleShowcaseScene::BeginPerformance(LucianCharacter& player)
{
    const std::size_t count = m_Settings.Performances.size();
    if (count > 1 && m_HasPerformance)
    {
        std::uniform_int_distribution<std::size_t> distribution(1, count - 1);
        m_PerformanceIndex = (m_PerformanceIndex + distribution(m_Random)) % count;
    }
    else
    {
        std::uniform_int_distribution<std::size_t> distribution(0, count - 1);
        m_PerformanceIndex = distribution(m_Random);
    }
    m_HasPerformance = true;
    m_IsFadingOut = false;
    m_ElapsedSeconds = 0.0f;
    m_FadeOutElapsedSeconds = 0.0f;
    m_ActionElapsedSeconds = 0.0f;
    m_NextActionIndex = 0;
    player.ResetActionPresentation(m_InitialTransform);
    player.SetPresentationOpacity(0.0f);
}

void TitleShowcaseScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    const std::shared_ptr<LucianCharacter> player = m_Player.lock();
    if (!player) return;

    m_ElapsedSeconds += realDeltaTime;
    const float actionDeltaTime = realDeltaTime * m_Settings.TimeScale;
    m_ActionElapsedSeconds += actionDeltaTime;
    LucianActionController::Input input;
    // 通常移動の入力は与えず、各 Action の固有移動だけを残す。
    input.IsHeavyAttackHeld = m_ActionElapsedSeconds < m_Settings.HoldSeconds;
    const TitleShowcaseSettings::Performance& performance = m_Settings.Performances[m_PerformanceIndex];
    const std::vector<LucianActionState>& actions = performance.Actions;
    // 長押し派生も既存の入力判定と先行転場を通す。
    input.IsLightAttackHeld = m_NextActionIndex < actions.size() && actions[m_NextActionIndex] == LucianActionState::SpinAttack;
    if (m_NextActionIndex < actions.size() && player->GetActionState() == actions[m_NextActionIndex])
    {
        ++m_NextActionIndex;
        m_ActionElapsedSeconds = 0.0f;
    }
    std::optional<LucianActionState> requestedAction;
    if (!m_IsFadingOut && m_NextActionIndex < actions.size())
    {
        requestedAction = actions[m_NextActionIndex];
    }
    game.GetCollisionSystem().BeginFrame();
    // 通常の入力処理後に開始を要求し、跳躍要求を消さずに移動処理へ渡す。
    const LucianCharacter::ActionResult result = player->UpdateActionPresentation(input, requestedAction, performance.Direction, actionDeltaTime);
    if (result == LucianCharacter::ActionResult::Started)
    {
        ++m_NextActionIndex;
        m_ActionElapsedSeconds = 0.0f;
    }
    const LucianActionTable::ActionStateEntry& state = LucianActionTable::GetActionStateEntry(player->GetActionState());
    const bool isFinished = m_NextActionIndex == actions.size() && !state.IsExclusive && player->GetMovement().IsGrounded();
    if (!m_IsFadingOut && ((isFinished && m_ElapsedSeconds >= m_Settings.MinShowSeconds) || m_ElapsedSeconds >= m_Settings.MaxShowSeconds))
    {
        // 終了しない移動や、開始条件を満たせない要求も次の演出へ進める。
        m_IsFadingOut = true;
    }
    float opacity = std::min(m_ElapsedSeconds / m_Settings.FadeInSeconds, 1.0f);
    if (m_IsFadingOut)
    {
        m_FadeOutElapsedSeconds += realDeltaTime;
        opacity *= std::max(1.0f - m_FadeOutElapsedSeconds / m_Settings.FadeOutSeconds, 0.0f);
    }
    player->SetPresentationOpacity(opacity);
    if (m_IsFadingOut && m_FadeOutElapsedSeconds >= m_Settings.FadeOutSeconds)
    {
        BeginPerformance(*player);
    }
    UpdateCamera(*player, realDeltaTime);
}

void TitleShowcaseScene::UpdateCamera(const LucianCharacter& player, float realDeltaTime)
{
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras) return;

    m_OrbitRadians = std::fmod(m_OrbitRadians + DirectX::XMConvertToRadians(m_Settings.OrbitDegreesPerSecond) * realDeltaTime, DirectX::XM_2PI);
    const float pitch = DirectX::XMConvertToRadians(m_Settings.PitchDegrees);
    const float radius = m_Settings.CameraDistance * std::cos(pitch);
    const Vector3 target = player.GetTransform().GetPosition() + m_Settings.TargetOffset;
    const Vector3 offset(std::sin(m_OrbitRadians) * radius,
        m_Settings.CameraDistance * std::sin(pitch), -std::cos(m_OrbitRadians) * radius);
    cameras->GetCamera().SetView(target + offset, target);
}

void TitleShowcaseScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)game;
    (void)camera;
    (void)input;
    if (m_OpeningElapsedSeconds >= m_Settings.OpeningFadeInSeconds) return;

    // タイトル文字も描かれた後、黒い幕を退けて画面全体を一度だけ表示する。
    const float progress = m_OpeningElapsedSeconds / m_Settings.OpeningFadeInSeconds;
    const float visibility = progress * progress * (3.0f - 2.0f * progress);
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    m_OpeningOverlay.Begin();
    m_OpeningOverlay.AddRect(0.0f, 0.0f, width, height, Color(0.0f, 0.0f, 0.0f, 1.0f - visibility));
    m_OpeningOverlay.Draw(renderer);
}
