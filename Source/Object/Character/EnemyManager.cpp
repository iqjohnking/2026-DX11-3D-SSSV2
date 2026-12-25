#include "Object/Character/EnemyManager.h"

#include <algorithm>
#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"
#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
#include "Object/ObjectManager.h"

// ===== 準備 =====

EnemyManager::EnemyManager(ObjectManager& objects, BulletManager& bullets)
    : m_Objects(objects), m_Bullets(bullets)
{
}

bool EnemyManager::PreloadResources(EnemyRobotType type, const std::atomic_bool& cancelled, std::string& error)
{
    switch (type)
    {
    case EnemyRobotType::Melee: return EnemyRobotMelee::PreloadResources(cancelled, error);
    case EnemyRobotType::Ranged: return EnemyRobotRanged::PreloadResources(cancelled, error);
    case EnemyRobotType::Flying: return EnemyRobotFlying::PreloadResources(cancelled, error);
    case EnemyRobotType::Boss: return EnemyRobotBoss::PreloadResources(cancelled, error);
    }
    error = "Unknown enemy robot type.";
    return false;
}

// ===== 生成と削除 =====

std::shared_ptr<EnemyRobotBase> EnemyManager::Spawn(const std::string& id, EnemyRobotType type,
    std::weak_ptr<CharacterBase> target, const Transform& world, std::string& error)
{
    std::shared_ptr<EnemyRobotBase> enemy;
    switch (type)
    {
    case EnemyRobotType::Melee: enemy = std::make_shared<EnemyRobotMelee>(std::move(target)); break;
    case EnemyRobotType::Ranged: enemy = std::make_shared<EnemyRobotRanged>(std::move(target), m_Bullets); break;
    case EnemyRobotType::Flying: enemy = std::make_shared<EnemyRobotFlying>(std::move(target), m_Bullets); break;
    case EnemyRobotType::Boss: enemy = std::make_shared<EnemyRobotBoss>(std::move(target), m_Bullets); break;
    }
    enemy->SetWorldTransform(world);
    if (!enemy->Initialize(error)) return nullptr;

    enemy->SetCombatEnabled(m_IsCombatEnabled);
    enemy->SetAlertSeconds(m_AlertSeconds);
    // 敵は世界より先に解放されるため、管理者を参照してよい。
    enemy->SetDefeatListener([this, id](std::uint64_t enemyId)
    {
        if (m_DefeatListener)
        {
            m_DefeatListener(enemyId, id);
        }
    });
    enemy->SetTurnQuery([this, self = enemy.get()]() { return CanTakeTurn(*self); });
    m_Objects.Add(enemy);
    m_Entries.push_back({id, enemy});
    return enemy;
}

void EnemyManager::Remove(EnemyRobotBase& enemy)
{
    m_Objects.Remove(enemy);
}

// ===== 指揮 =====

void EnemyManager::SetCombatEnabled(bool isEnabled)
{
    m_IsCombatEnabled = isEnabled;
    for (const Entry& entry : m_Entries)
    {
        entry.Enemy->SetCombatEnabled(isEnabled);
    }
}

void EnemyManager::SetAlertSeconds(float seconds)
{
    m_AlertSeconds = seconds;
    for (const Entry& entry : m_Entries)
    {
        entry.Enemy->SetAlertSeconds(seconds);
    }
}

bool EnemyManager::Command(const std::string& id, EnemyRobotBase::ActionState state)
{
    const std::shared_ptr<EnemyRobotBase> enemy = Find(id);
    return enemy && enemy->TryStartAction(state);
}

bool EnemyManager::CanTakeTurn(const EnemyRobotBase& self) const
{
    // 順番は預けず、毎回出手中の敵を数える。倒れた敵や中断した敵は数に入らない。
    return std::ranges::none_of(m_Entries, [&self](const Entry& entry)
    {
        const EnemyRobotBase& other = *entry.Enemy;
        return &other != &self && other.IsMelee() == self.IsMelee() && !other.IsDestroyRequested() &&
            other.IsAlive() && other.IsCombatEnabled() && other.IsEngaging();
    });
}

// ===== 細部 =====

std::shared_ptr<EnemyRobotBase> EnemyManager::Find(const std::string& id) const
{
    const auto found = std::ranges::find_if(m_Entries, [&id](const Entry& entry)
    {
        return entry.Id == id && !entry.Enemy->IsDestroyRequested();
    });
    return (found == m_Entries.end()) ? nullptr : found->Enemy;
}

void EnemyManager::EndFrame()
{
    std::erase_if(m_Entries, [](const Entry& entry) { return entry.Enemy->IsDestroyRequested(); });
}
