#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

#include <algorithm>
#include <utility>

#include "Audio/SoundManager.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Character/GroundAttackWarning.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====
EnemyRobotMelee::EnemyRobotMelee(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles)
    : EnemyRobotBase(objects, collision, particles, true), m_AIController(*this, GetActionController(), std::move(target)),
      m_DischargeParticles(std::move(particles))
{
    Collider attack;
    attack.kind = ColliderKind::Attack;
    attack.type = ColliderType::Sphere;
    attack.IsEnabled = false;
    m_ElectricAttackColliderId = AddCollider(std::move(attack)).GetId();
}

bool EnemyRobotMelee::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    if (!EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, outData, error)) return false;

    ParticleEffectData discharge;
    return ParticleEffectPresets::Load("RobotElectricDischarge", discharge, error) && m_DischargeParticles.Initialize(discharge, error);
}

bool EnemyRobotMelee::InitializeGroundWarning(std::weak_ptr<ObjectBase> owner, std::string& error)
{
    std::shared_ptr<GroundAttackWarning> warning = std::make_shared<GroundAttackWarning>(GetObjectManager());
    if (!warning->Initialize(std::move(owner), error)) return false;
    GetObjectManager().Add(warning);
    m_GroundWarning = std::move(warning);
    return true;
}

void EnemyRobotMelee::SetActive(bool isActive)
{
    EnemyRobotBase::SetActive(isActive);
    if (!isActive)
    {
        GetActionController().CancelElectricAttack();
        m_DischargeParticles.ClearParticles();
    }
}

void EnemyRobotMelee::Update(float deltaTime)
{
    // 放電の判定は activeSeconds の間だけ残す。命中は一回の放電につき一度まで。
    m_ElectricAttackRemainingSeconds = std::max(0.0f, m_ElectricAttackRemainingSeconds - deltaTime);
    if (m_ElectricAttackRemainingSeconds <= 0.0f)
    {
        if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
        {
            attack->IsEnabled = false;
        }
    }
    EnemyRobotBase::Update(deltaTime);

    const std::optional<float> chargeProgress = GetActionController().GetElectricChargeProgress();
    if (m_GroundWarning && chargeProgress.has_value())
    {
        const EnemyRobotElectricAttackSettings& settings = GetElectricAttackSettings();
        m_GroundWarning->Show(GetTransform().GetPosition(), settings.Radius, *chargeProgress, settings.WarningColor);
    }
}

void EnemyRobotMelee::OnElectricChargeStarted()
{
    SetElectricChargeArcsEnabled(true);
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        m_IsChargeSoundActive = sounds->Play("RobotElectricCharge");
    }
}

void EnemyRobotMelee::OnElectricDischarge()
{
    // 蓄力を完走したので、充電音は最後まで鳴らす。
    m_IsChargeSoundActive = false;
    SetElectricChargeArcsEnabled(false);
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
    const EnemyRobotElectricAttackSettings& settings = GetElectricAttackSettings();
    const Vector3 groundCenter = GetTransform().GetPosition();
    if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
    {
        attack->sphere = {GetBodyCenter(), settings.Radius};
        attack->Attack = settings.Attack;
        attack->IsEnabled = true;
        m_ElectricAttackRemainingSeconds = settings.ActiveSeconds;
        m_HasElectricDischargeHit = false;
    }
    m_DischargeParticles.EmitAt(groundCenter);
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->Play("RobotElectricDischarge");
    }
}

void EnemyRobotMelee::OnElectricAttackEnded()
{
    // 蓄力の途中で被弾・死亡・無効化された場合だけ、充電音を止める。
    if (m_IsChargeSoundActive)
    {
        m_IsChargeSoundActive = false;
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->Stop("RobotElectricCharge");
        }
    }
    SetElectricChargeArcsEnabled(false);
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
    m_ElectricAttackRemainingSeconds = 0.0f;
    if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
    {
        attack->IsEnabled = false;
    }
}

void EnemyRobotMelee::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const CollisionEvent& event = events[i];
        if (event.OwnColliderId != m_ElectricAttackColliderId) continue;

        const CharacterBase* target = dynamic_cast<const CharacterBase*>(event.Other);
        if (!target || !target->IsAlive() || !IsEnemyOf(*target))
        {
            responses[i].IsAccepted = false;
        }
    }
}

void EnemyRobotMelee::OnCollision(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider)
{
    if (!IsAlive() || m_HasElectricDischargeHit || ownCollider.kind != ColliderKind::Attack || otherCollider.kind != ColliderKind::Hurt) return;

    const Collider* attack = FindCollider(m_ElectricAttackColliderId);
    if (!attack || !attack->IsEnabled) return;
    CharacterBase* target = dynamic_cast<CharacterBase*>(&other);
    if (!target || !target->IsAlive() || !IsEnemyOf(*target)) return;

    // Hurt が複数あっても、一回の放電でプレイヤーに一度だけ当てる。
    m_HasElectricDischargeHit = true;
    const Vector3 direction = otherCollider.GetCenter() - ownCollider.GetCenter();
    target->TakeHit(MakeHitInfo(ownCollider, otherCollider, direction));
}

// ===== 行動の選択 =====
void EnemyRobotMelee::UpdateAI(float deltaTime)
{
    (void)deltaTime;
    m_AIController.Update();
}
