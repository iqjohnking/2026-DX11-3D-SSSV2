#pragma once

#include <map>
#include <string>
#include <vector>
#include <atomic>
#include <memory>
#include "Graphics/Particles/ParticleEffectData.h"

class ParticleEffect;

/// assets/settings/particles.json の名前付きエフェクトを読み込む。調整値は設定ファイルだけに置く。
namespace ParticleEffectLoader
{
    constexpr const char* kPath = "assets/settings/particles.json";

    // エフェクトの構成。発射元は名前で指す。
    struct EffectDefinition
    {
        bool IsLooping = false;
        std::vector<std::string> EmitterNames;
    };
    // 設定ファイル全体（emitterDefaults を適用済みの発射元と、エフェクトの構成）。
    struct Document
    {
        std::map<std::string, ParticleEmitterData> Emitters;
        std::map<std::string, EffectDefinition> Effects;
        // emitterDefaults だけを当てた発射元。編集で白紙の発射元を作るときの元。
        ParticleEmitterData EmitterDefaults;
    };

    /// エフェクトが使う画像・モデル・シェーダーを先に読み込む。
    /// 中止時は false を返す。中止を理由とするメッセージは error に書かない。
    bool Preload(const std::string& effectName, const std::atomic_bool& cancelled, std::string& error);
    bool Load(const std::string& effectName, ParticleEffectData& outData, std::string& error);
    /// 名前のエフェクトを読み込んで新しく作る。失敗時は nullptr と error を返す。
    std::unique_ptr<ParticleEffect> Create(const std::string& effectName, std::string& error);
#if defined(_DEBUG)
    /// 編集用の設定を読み込む。失敗時は false と理由を返し、outDocument を変更しない。
    bool LoadDocument(Document& outDocument, std::string& error);
    /// 編集中の内容からエフェクトを組み立てる（保存前の試し再生用）。
    bool BuildEffect(const Document& document, const std::string& effectName, ParticleEffectData& outData, std::string& error);
    /// 読み込み時と同じ条件で発射元を確認する。
    bool CheckEmitterData(const ParticleEmitterData& emitter, std::string& error);
    /// 発射元の設定を emitterDefaults との差分で保存し、エフェクトの loop と発射元リストを書く。
    /// 文書から除かれた発射元とエフェクトはファイルからも消す。
    bool SaveDocument(const Document& document, std::string& error);
    /// 編集パネルの選択肢用。effects に並ぶエフェクト名を名前順で返す。失敗時は false と error を返し、出力を変更しない。
    bool GetEffectNames(std::vector<std::string>& outNames, std::string& error);
#endif
}
