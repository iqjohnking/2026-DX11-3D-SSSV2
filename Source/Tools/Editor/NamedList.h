#pragma once

#include <map>
#include <set>
#include <string>
#include <utility>

namespace NamedList
{
    enum class Action { None, Add, Duplicate, Rename, Delete };

    /// 一覧に起きた変更。Name は元の項目、NewName は追加・複製・改名でできた名前。
    struct Change
    {
        Action Type = Action::None;
        std::string Name;
        std::string NewName;
    };

    // ----- 保存待ちの改名 -----

    /// 参照先へまだ反映していない改名。保存するときに、画面側がまとめて参照先を書き換える。
    class PendingRenames
    {
    public:
        /// 読み込みと保存の後に、ファイルにある項目で始め直す。
        template <typename Map>
        void Reset(const Map& savedItems)
        {
            m_Names.clear();
            m_SavedNames.clear();
            for (const auto& [name, item] : savedItems)
            {
                m_SavedNames.insert(name);
            }
        }

        /// 続けて改名しても、ファイル上の名前から最後の名前への一組にまとめる。まだ保存していない項目は参照先がないので覚えない。
        void Record(const std::string& from, const std::string& to)
        {
            const std::string savedName = GetSavedName(from);
            m_Names.erase(savedName);
            if (savedName != to && m_SavedNames.contains(savedName))
            {
                m_Names[savedName] = to;
            }
        }

        void Forget(const std::string& name) { m_Names.erase(GetSavedName(name)); }

        /// 編集稿での名前から、参照先が今使っているファイル上の名前を返す。
        std::string GetSavedName(const std::string& name) const
        {
            for (const auto& [savedName, currentName] : m_Names)
            {
                if (currentName == name) return savedName;
            }
            return name;
        }

        /// ファイル上の名前から、編集稿での名前を返す。
        std::string GetCurrentName(const std::string& savedName) const
        {
            const auto renamed = m_Names.find(savedName);
            return renamed == m_Names.end() ? savedName : renamed->second;
        }

        /// 改名前の名前は、参照先を書き換えるまで別の項目に使わせない。source を元の名前へ戻すのはよい。
        bool IsReserved(const std::string& name, const std::string& source) const
        {
            const auto renamed = m_Names.find(name);
            return renamed != m_Names.end() && renamed->second != source;
        }

        bool IsEmpty() const { return m_Names.empty(); }
        /// ファイル上の名前 -> 編集稿での名前。
        const std::map<std::string, std::string>& GetNames() const { return m_Names; }

    private:
        std::map<std::string, std::string> m_Names;
        std::set<std::string> m_SavedNames;
    };

    /// 同じ形式の設定だけで使う。ファイル単位の操作は各エディタで行う。
    template <typename Map>
    bool ApplyChange(const Change& change, Map& items, const typename Map::mapped_type& newItem,
        std::string& selectedName, PendingRenames* renames = nullptr)
    {
        switch (change.Type)
        {
        case Action::Add:
            items.emplace(change.NewName, newItem);
            break;
        case Action::Duplicate:
            items.emplace(change.NewName, items.at(change.Name));
            break;
        case Action::Rename:
        {
            auto node = items.extract(change.Name);
            node.key() = change.NewName;
            items.insert(std::move(node));
            if (renames) renames->Record(change.Name, change.NewName);
            break;
        }
        case Action::Delete:
            items.erase(change.Name);
            if (renames) renames->Forget(change.Name);
            break;
        default:
            return false;
        }
        selectedName = change.NewName;
        return true;
    }
}
