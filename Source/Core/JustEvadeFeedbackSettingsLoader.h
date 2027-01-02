#pragma once

#include <string>

struct JustEvadeFeedbackSettings;

/// ジャスト回避の画面演出の設定を just_evade_feedback.json から読み込む。
namespace JustEvadeFeedbackSettingsLoader
{
    constexpr const char* kPath = "assets/settings/just_evade_feedback.json";
    /// 形式と値の範囲を検証し、成功時に outSettings へ格納する。
    bool Load(JustEvadeFeedbackSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const JustEvadeFeedbackSettings& settings, std::string& message);
#endif
}
