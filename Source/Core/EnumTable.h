#pragma once

#include <cassert>
#include <cstddef>

/// enum の値と名前などを一行ずつ結び付けた表の、確認と引き方。並び順には頼らない。
/// 行数が enum の値の数と同じで、値に重複がなければ、全ての値が一度ずつある。
namespace EnumTable
{
    /// member の値が表の中で重複していないか。static_assert で使う。
    template <typename Entry, typename Value, std::size_t Count>
    consteval bool HasUniqueValues(const Entry (&entries)[Count], Value Entry::* member)
    {
        for (std::size_t i = 0; i < Count; ++i)
        {
            for (std::size_t j = i + 1; j < Count; ++j)
            {
                if (entries[i].*member == entries[j].*member) return false;
            }
        }
        return true;
    }

    /// member が value の行を返す。全ての値を持つ表だけに使う。
    template <typename Entry, typename Value, std::size_t Count>
    constexpr const Entry& Find(const Entry (&entries)[Count], Value Entry::* member, Value value)
    {
        for (const Entry& entry : entries)
        {
            if (entry.*member == value) return entry;
        }
        assert(false && "The table has no row for this value.");
        return entries[0];
    }
}
