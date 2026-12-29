#pragma once

#include <map>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include "Scene/Definition/ObjectOutlineSettings.h"
#include "Scene/Definition/SceneDefinition.h"

class Game;
class ObjectManager;
class ObjectBase;
class PlayableCharacterBase;
class Texture;

/// 配置データから世界のオブジェクトを作り、配置 ID と実体を対応付ける。
class SceneDefinitionApplier final
{
public:
    // 地形、プレイヤー、敵の順に初期化し、ObjectManager へ登録する。
    /// 配置に必要な素材を先に読み込む。オブジェクトの登録は CreateObjects で行う。
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    /// 配置からオブジェクトを初期化し、ObjectManager へ登録する。
    bool CreateObjects(Game& game, const SceneDefinition& definition, const std::shared_ptr<const Texture>& groundIndicatorTexture, std::string& error);
#if defined(_DEBUG)
    /// 保存した演出だけを更新し、物件の変更として扱わない。
    void UpdateCutscene(const CutsceneDefinition& prepared)
    {
        m_Definition.PreparedCutscenes.insert_or_assign(prepared.Id, prepared);
    }
    /// エフェクトの改名を反映済みの配置へ移す。作り終えたオブジェクトは発射元を持っているので変えない。
    void RenameEffects(const std::function<void(std::string& effectName)>& rename) { m_Definition.VisitEffectNames(rename); }
    /// Debug の即時編集で、配置の変更分を現在のオブジェクトへ反映する。
    bool ApplyChanges(Game& game, const SceneDefinition& definition, bool isSettingsChanged, std::string& error);
#endif
    /// 倒されて消えた敵を、配置した場所へ作り直す。id は配置にある敵を渡す。
    bool RespawnEnemy(Game& game, const std::string& id, std::string& error);
    /// 配置と対応表を消す。オブジェクトの破棄は ObjectManager が担当する。
    void Clear();
    /// 世界へ反映済みの配置を返す。遊びで移動した座標は含めない。
    const SceneDefinition& GetAppliedDefinition() const { return m_Definition; }
#if defined(_DEBUG)
    std::uint64_t GetSettingsRevision() const { return m_SettingsRevision; }
    /// ApplyChanges の確定時、または途中まで受け付けた内容を残して打ち切る時に進む番号。
    std::uint64_t GetObjectRevision() const { return m_ObjectRevision; }
#endif
    std::shared_ptr<ObjectBase> FindObject(const std::string& id) const;
#if defined(_DEBUG)
    /// 外観リセットに使う、オブジェクト生成時の設定を返す。
    const SceneObjectAppearanceSettings* GetDefaultAppearance(const std::string& id) const;
#endif
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    /// 種類ごとの外輪郭。CreateObjects で rendering.json から読み、生成するオブジェクトへ設定する。
    const ObjectOutlineSettings& GetOutlineSettings() const { return m_Outlines; }
#if defined(_DEBUG)
    /// Debug の即時編集で、同じ種類の現在のオブジェクトすべてへ反映する。
    void SetOutlineSettings(const ObjectOutlineSettings& settings);
#endif

private:
    bool RejectChanges(SceneDefinition& accepted, const std::string& id, std::string& error);
#if defined(_DEBUG)
    bool ApplyObjectChange(Game& game, const SceneDefinition& definition, const SceneObjectDefinition& next,
        const SceneObjectDefinition& previous, SceneDefinition& accepted, std::string& error);
#endif
    struct Binding
    {
        std::weak_ptr<ObjectBase> Object;
#if defined(_DEBUG)
        SceneObjectAppearanceSettings DefaultAppearance;
#endif
    };
    /// 配置の確定後に、砂地へ完全に埋まった建物の衝突形状を無効にする。毎フレームは呼ばない。
    void UpdateBuriedBuildingColliders();
    bool ApplyTransformHierarchy(ObjectManager& objects, const SceneDefinition& definition, std::string& error);
    bool CreateObject(Game& game, const SceneDefinition& scene, const SceneObjectDefinition& definition, std::string& error);
    SceneDefinition m_Definition;
    ObjectOutlineSettings m_Outlines;
    // 配置ファイルの ID から、現在のオブジェクトを参照する対応表。
    std::map<std::string, Binding> m_Objects;
#if defined(_DEBUG)
    std::uint64_t m_SettingsRevision = 0;
    std::uint64_t m_ObjectRevision = 0;
#endif
};
