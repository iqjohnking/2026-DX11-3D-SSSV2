#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Graphics/Animation/MorphMesh.h"

class SkinnedModel;
struct LucianExpressionSettings;
struct SkinnedMeshReplacement;

/// Lucian の表情。今の顔から次の表情へ重みを移し、変形した体のメッシュを描画へ渡す。
class LucianExpression final
{
public:
    /// モーフを持つメッシュを探す。model は借用し、この表情より長く生存させる。
    bool Initialize(const SkinnedModel& model, std::string& error);
    /// 表情の設定が、モデルにあるモーフだけを使っているか確かめる。
    bool ValidateSettings(const std::map<std::string, LucianExpressionSettings, std::less<>>& expressions, std::string& error) const;

    /// 今の顔から settings の表情へ移り始める。
    void Play(const LucianExpressionSettings& settings);
    /// 無表情へ戻り始める。時間は再生中の表情の BlendOutSeconds を使う。
    void Stop();
    /// 動作に合わせてゲーム時間で表情を切り替える。
    void Update(float gameDeltaTime);
    /// 変形したメッシュを、描画で差し替える一覧へ足す。無表情なら何も足さない。
    void AddMeshReplacements(std::vector<SkinnedMeshReplacement>& outReplacements) const;

    /// 一文字のモーフ（A・I・U・E・O）は口の形だけを作る。それ以外は目と眉を含む表情。
    static bool IsMouthShape(std::string_view morphName) { return morphName.size() == 1; }

#if defined(_DEBUG)
    const std::vector<std::string>& GetMorphNames() const { return m_MorphNames; }
    /// 再生中の表情の代わりに settings の顔を見せる。見せている間、編集画面が毎フレーム呼ぶ。
    void ShowPreview(const LucianExpressionSettings& settings);
    /// 編集画面が描画の最後に毎フレーム呼ぶ。ShowPreview が呼ばれなくなっていたら、再生中の表情へ戻す。
    /// 世界が止まっている間は Update が来ないので、ここで戻す。
    void StopUnusedPreview();
#endif

private:
    std::vector<float> MakeWeights(const LucianExpressionSettings& settings) const;
    void StartBlend(std::vector<float> targetWeights, float seconds);
    // 前回と違う時だけ、顔のメッシュを作り直す。
    void ApplyWeights(const std::vector<float>& weights);

    // 体は材質で顔とそれ以外に分かれているので、同じ重みで両方を動かす。
    struct Part
    {
        std::size_t MeshIndex = 0;
        MorphMesh Mesh;
    };
    std::vector<Part> m_Parts;
    std::vector<std::string> m_MorphNames;

    // 以下の重みは、どれも m_MorphNames と同じ並び。
    std::vector<float> m_StartWeights;
    std::vector<float> m_TargetWeights;
    std::vector<float> m_Weights;
    // 顔のメッシュに反映済みの重み。反映に失敗したら空にし、次のフレームでやり直す。
    std::vector<float> m_AppliedWeights;
    float m_BlendSeconds = 0.0f;
    float m_BlendElapsedSeconds = 0.0f;
    float m_BlendOutSeconds = 0.0f;
    bool m_IsPlaying = false;
#if defined(_DEBUG)
    bool m_IsPreviewShown = false;
    // 前回の StopUnusedPreview より後に ShowPreview が呼ばれた。
    bool m_IsPreviewRequested = false;
#endif
};
