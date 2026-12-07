#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>

/// 一回のプレイで撃破した敵。配置 ID と実体 ID は別に記録する。
class StageProgress final
{
public:
    /// 同じ実体の撃破を二重に数えず、配置 ID でも撃破済みかを検索できるようにする。
    void RecordDefeat(std::uint64_t enemyId, const std::string& placementId)
    {
        if (m_DefeatedInstances.insert(enemyId).second)
        {
            m_DefeatedPlacements.insert(placementId);
        }
    }

    std::size_t GetDefeatedEnemyCount() const { return m_DefeatedInstances.size(); }
    bool HasDefeatedEnemy(const std::string& placementId) const { return m_DefeatedPlacements.contains(placementId); }

private:
    std::unordered_set<std::uint64_t> m_DefeatedInstances;
    std::unordered_set<std::string> m_DefeatedPlacements;
};
