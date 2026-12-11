#pragma once

#include <string>

struct PlayerHitFeedbackSettings;

/// 主役の被弾の反応の設定を player_hit_feedback.json から読み込む。
namespace PlayerHitFeedbackSettingsLoader
{
    constexpr const char* kPath = "assets/settings/player_hit_feedback.json";
    /// 形式と値の範囲を検証し、成功時に outSettings へ格納する。
    bool Load(PlayerHitFeedbackSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const PlayerHitFeedbackSettings& settings, std::string& message);
#endif
}
