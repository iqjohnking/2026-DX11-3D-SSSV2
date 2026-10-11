#include "LucianCharacter.h"

#include "ResourceManager.h"
#include "Renderer.h"
#include "ShaderSlots.h"

namespace
{
    // V1 が現在使用するモデル。
    constexpr const char* kModelPath = "assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_FaceSDF.fbx";
    constexpr const char* kAreaMaskPath = "assets/model/DrHeart_Lucian_SF/TEX_Body--mask_1face0body.png";
    constexpr const char* kFaceSDFPath = "assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png";

    bool IsCombatAnimation(LucianAnimationController::State state)
    {
        using State = LucianAnimationController::State;
        switch (state)
        {
        case State::CombatIdle:
        case State::AttackA:
        case State::AttackARecovery:
        case State::AttackB:
        case State::AttackBRecovery:
        case State::AttackC:
            return true;
        default:
            return false;
        }
    }
}

LucianCharacter::LucianCharacter(int maxHealth, GameObjectCollection& objects)
    : PlayableCharacterBase(maxHealth), m_Objects(objects)
{
}

bool LucianCharacter::Initialize(std::string& error)
{
    const auto resources = ResourceManager::GetInstance();
    auto model = resources->LoadSkinnedModel(kModelPath, error);
    if (!model) return false;
    auto shader = resources->LoadShader("shader/SU_SkinningVS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error, true);
    if (!shader || !m_SkinningPalette.Initialize(error)) return false;
    auto areaMask = resources->LoadTexture(kAreaMaskPath, error, TextureSamplingMode::Raw);
    if (!areaMask) return false;
    auto faceSDF = resources->LoadTexture(kFaceSDFPath, error, TextureSamplingMode::Raw);
    if (!faceSDF) return false;
    const int headNode = model->GetSkeleton().FindNodeIndex("Head");
    if (headNode < 0)
    {
        error = "Lucian skeleton is missing the Head node required for Face SDF.";
        return false;
    }
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_AreaMaskTexture = std::move(areaMask);
    m_FaceSDFTexture = std::move(faceSDF);
    m_HeadNodeIndex = headNode;
    if (!m_Animation.Initialize(kModelPath, m_Model->GetSkeleton(), error)) return false;
    if (!m_Sword.Initialize(m_Model->GetSkeleton(), error) || !m_Drone.Initialize(error)) return false;
    UpdateWeapons(0.0f);
    return true;
}

void LucianCharacter::Update(float deltaTime)
{
    if (!IsAlive())
        return;

    m_Animation.Update(deltaTime);
    // 未実装。入力と行動を判断し、移動を更新する。
    UpdateWeapons(deltaTime);
    // 未実装。刀の攻撃形状を本体の Collider に反映する。
}

void LucianCharacter::UpdateWeapons(float deltaTime)
{
    const auto& transform = GetTransform();
    m_Drone.Update(transform.GetPosition(), transform.GetRotation().y, deltaTime);
    // Animator の現在姿勢を渡す。武器側はキャラクターや入力を読み取らない。
    m_Sword.Update(transform.GetWorldMatrix(),
        m_Animation.GetNodeModelMatrix(m_Sword.GetGripNodeIndex()),
        m_Animation.GetNodeModelMatrix(m_Sword.GetBackNodeIndex()),
        IsCombatAnimation(m_Animation.GetState()), deltaTime);
}

void LucianCharacter::BindFaceSDF()
{
    using namespace DirectX::SimpleMath;
    // V1 と同じ Head の現在姿勢から、モデルの -Z 前方・+X 右・+Y 上を求める。
    const Matrix headWorld = m_Animation.GetNodeModelMatrix(m_HeadNodeIndex) * GetTransform().GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal({0.0f, 0.0f, -1.0f}, headWorld);
    Vector3 right = Vector3::TransformNormal(Vector3::UnitX, headWorld);
    Vector3 up = Vector3::TransformNormal(Vector3::Up, headWorld);
    forward.Normalize();
    right.Normalize();
    up.Normalize();
    Renderer::GetInstance()->SetFaceSDF(forward, right, up, true);
    m_FaceSDFTexture->SetGpu(ShaderSlots::FaceSDFTexture);
}

void LucianCharacter::Draw()
{
    if (!IsAlive() || !m_Model || !m_Shader) return;
    const auto renderer = Renderer::GetInstance();
    // V1 と同じく、髪や服の両面を描画する。後続物件には既定の Cull を戻す。
    renderer->SetCullMode(D3D11_CULL_NONE);
    m_Shader->SetGpu();
    renderer->BindToonForDraw(m_AreaMaskTexture.get());
    renderer->BindAlphaDither(m_AlphaDitherParams);
    BindFaceSDF();
    m_SkinningPalette.Bind(m_Animation.GetBoneMatrices());
    m_Model->Draw(GetTransform().GetWorldMatrix(), m_Appearance.Parameters, m_Appearance.GetTextureOverrides());
    renderer->SetCullMode(D3D11_CULL_BACK);
    // 次の装備・物件へ、顔のマスクや頭の姿勢を残さない。
    renderer->BindToonForDraw();
    m_Sword.Draw(m_AlphaDitherParams);
    m_Drone.Draw();
}

void LucianCharacter::FireDrone()
{
    if (IsAlive())
        m_Drone.Fire(m_Objects);
}

void LucianCharacter::AttackWithSword()
{
    if (IsAlive())
        m_Sword.Attack();
}

void LucianCharacter::OnDeath()
{
    // 未実装。操作と攻撃を止め、死亡演出や削除要求を行う。
    // 発射済みの弾はシーンの集合が所有し、Lucian とは独立して更新する。
}
