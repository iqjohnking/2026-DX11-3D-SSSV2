#pragma once

#include <string>

struct SwordKillFeedbackSettings;

/// 剣で敵を倒した一撃の演出の設定を sword_kill_feedback.json から読み込む。
namespace SwordKillFeedbackSettingsLoader
{
    constexpr const char* kPath = "assets/settings/sword_kill_feedback.json";
    /// 形式と値の範囲を検証し、成功時に outSettings へ格納する。
    bool Load(SwordKillFeedbackSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const SwordKillFeedbackSettings& settings, std::string& message);
#endif
}
