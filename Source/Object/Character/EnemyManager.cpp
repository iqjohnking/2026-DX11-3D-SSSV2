#include "Object/Character/EnemyManager.h"

#include <algorithm>
#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
#include "Object/ObjectManager.h"

// ===== 準備 =====

EnemyManager::EnemyManager(ObjectManager& objects, BulletManager& bullets)
    : m_Objects(objects), m_Bullets(bullets)
{
}

// ===== 生成と削除 =====

std::shared_ptr<EnemyRobotBase> EnemyManager::Spawn(const std::string& id, EnemyRobotBase::Variant variant,
    std::weak_ptr<CharacterBase> target, const Transform& world, std::string& error)
{
    std::shared_ptr<EnemyRobotBase> enemy;
    if (variant == EnemyRobotBase::Variant::Melee)
    {
        enemy = std::make_shared<EnemyRobotMelee>(std::move(target));
    }
    else
    {
        enemy = std::make_shared<EnemyRobotRanged>(std::move(target), m_Bullets, variant == EnemyRobotBase::Variant::Flying);
    }
    enemy->SetWorldTransform(world);
    if (!enemy->Initialize(error)) return nullptr;

    enemy->SetCombatEnabled(m_IsCombatEnabled);
    // 敵は世界より先に解放されるため、管理者を参照してよい。
    enemy->SetDefeatListener([this, id](std::uint64_t enemyId)
    {
        if (m_DefeatListener)
        {
            m_DefeatListener(enemyId, id);
        }
    });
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

bool EnemyManager::Command(const std::string& id, EnemyRobotBase::ActionState state)
{
    const std::shared_ptr<EnemyRobotBase> enemy = Find(id);
    return enemy && enemy->TryStartAction(state);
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
