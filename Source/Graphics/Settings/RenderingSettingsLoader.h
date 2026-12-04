#pragma once

#include <functional>
#include <string>
#include <nlohmann/json.hpp>
#include "Graphics/Settings/RenderingSettingsData.h"

class ShadowMapPass;
class PostProcessPipeline;

// assets/settings/rendering.json の陰影・後処理を読み込む。Debug では保存も行う。
// 同じ文書の outline・lucian 区画は持ち主の層が変換し、ここは文書の読み書きと共通部分の確認だけを引き受ける。
namespace RenderingSettingsLoader
{
    constexpr const char* kPath = "assets/settings/rendering.json";

    // 他の層の区画を読む・確認する関数。document は文書全体で、失敗は例外で知らせる。
    using SectionReader = std::function<void(const nlohmann::json& document)>;

    // readOtherSections があれば同じ文書から続けて読む。どれかが失敗すると false を返し、出力を変更しない。
    bool Load(RenderingSettingsData& outData, std::string& message, const SectionReader& readOtherSections = {});
    // 共通部分を確認してから read を呼ぶ。他の層の区画だけを読むときに使う。
    bool LoadSections(const SectionReader& read, std::string& message);
#if defined(_DEBUG)
    using SectionWriter = std::function<void(nlohmann::ordered_json& document)>;
    // validateOtherSections は書き換えの前後に呼び、他の層の区画も確認する。writeOtherSections は他の層の区画を書き換える。
    bool Save(const ShadowMapPass& shadowPass, const PostProcessPipeline& postProcess, const SectionReader& validateOtherSections,
        const SectionWriter& writeOtherSections, std::string& message);
    // 他の層の区画だけを書き換えて保存する。
    bool SaveSections(const SectionReader& validateOtherSections, const SectionWriter& write, std::string& message);
#endif
}
