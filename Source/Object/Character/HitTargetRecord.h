#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

/// 一回の攻撃に関わった相手の Id の記録。同じ攻撃で同じ相手へ二度当てない、ジャスト回避された相手を外す、などに使う。
class HitTargetRecord final
{
public:
    bool Contains(std::uint64_t id) const { return std::ranges::find(m_Ids, id) != m_Ids.end(); }
    void Add(std::uint64_t id)
    {
        if (!Contains(id))
        {
            m_Ids.push_back(id);
        }
    }
    void Clear() { m_Ids.clear(); }
    std::span<const std::uint64_t> GetIds() const { return m_Ids; }

private:
    std::vector<std::uint64_t> m_Ids;
};
