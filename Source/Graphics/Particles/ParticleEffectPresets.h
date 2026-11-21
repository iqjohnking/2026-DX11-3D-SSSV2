#pragma once

#include <map>
#include <string>
#include <vector>
#include <atomic>
#include "Graphics/Particles/ParticleEffectData.h"

// assets/settings/particles.json の名前付きエフェクトを読み込む。調整値は設定ファイルだけに置く。
namespace ParticleEffectPresets
{
    constexpr const char* kPath = "assets/settings/particles.json";

    // エフェクトの構成。層は名前で指す。
    struct EffectDefinition
    {
        bool IsLooping = false;
        std::vector<std::string> Layers;
    };
    // 設定ファイル全体（layerDefaults を適用済みの層と、エフェクトの構成）。
    struct Document
    {
        std::map<std::string, ParticleEffectLayerData> Layers;
        std::map<std::string, EffectDefinition> Effects;
    };

    // 失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
    bool Preload(const std::string& effectName, const std::atomic_bool& cancelled, std::string& error);
    bool Load(const std::string& effectName, ParticleEffectData& outData, std::string& error);
#if defined(_DEBUG)
    // 編集用。読み込み・組み立て・確認・保存はどれも、失敗時に false と鍵の位置を含む error を返し、出力を変更しない。
    bool LoadDocument(Document& outDocument, std::string& error);
    // 編集中の内容からエフェクトを組み立てる（保存前の試し再生用）。
    bool BuildEffect(const Document& document, const std::string& effectName, ParticleEffectData& outData, std::string& error);
    // 読み込み時と同じ条件で層を確認する。
    bool CheckLayer(const ParticleEffectLayerData& layer, std::string& error);
    // 層は layerDefaults との差分で、エフェクトは loop だけを書き戻す。層の並びや追加・削除は文字で編集する。
    bool SaveDocument(const Document& document, std::string& error);
    // 編集パネルの選択肢用。effects に並ぶエフェクト名を名前順で返す。失敗時は false と error を返し、出力を変更しない。
    bool GetEffectNames(std::vector<std::string>& outNames, std::string& error);
#endif
}
