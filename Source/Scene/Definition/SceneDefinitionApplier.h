#pragma once

#include <map>
#include <atomic>
#include <memory>
#include <string>
#include "Scene/Definition/ObjectOutlineSettings.h"
#include "Scene/Definition/SceneDefinition.h"

class Game;
class ObjectManager;
class ObjectBase;
class PlayableCharacterBase;
class Texture;

// 配置データから世界のオブジェクトを作り、配置 ID と実体を対応付ける。
class SceneDefinitionApplier final
{
public:
    // 地形、プレイヤー、敵の順に初期化し、ObjectManager へ登録する。
    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool CreateObjects(Game& game, const SceneDefinition& definition, const std::shared_ptr<const Texture>& groundIndicatorTexture, std::string& error);
#if defined(_DEBUG)
    // Debug の即時編集で、配置の変更分を現在のオブジェクトへ反映する。
    bool ApplyChanges(Game& game, const SceneDefinition& definition, bool isSettingsChanged, std::string& error);
#endif
    // 配置と対応表を消す。オブジェクトの破棄は ObjectManager が担当する。
    void Clear();
    // 世界へ反映済みの配置を返す。遊びで移動した座標は含めない。
    const SceneDefinition& GetAppliedDefinition() const { return m_Definition; }
#if defined(_DEBUG)
    std::uint64_t GetSettingsRevision() const { return m_SettingsRevision; }
    // ApplyChanges が一部でも反映するたびに変わる番号。地形の移動・追加・削除を拾う。
    std::uint64_t GetObjectRevision() const { return m_ObjectRevision; }
#endif
    std::shared_ptr<ObjectBase> FindObject(const std::string& id) const;
#if defined(_DEBUG)
    // 外観リセットに使う、オブジェクト生成時の設定を返す。
    const SceneObjectAppearanceSettings* GetDefaultAppearance(const std::string& id) const;
#endif
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    // 種類ごとの外輪郭。CreateObjects で rendering.json から読み、生成するオブジェクトへ設定する。
    const ObjectOutlineSettings& GetOutlineSettings() const { return m_Outlines; }
#if defined(_DEBUG)
    // Debug の即時編集で、同じ種類の現在のオブジェクトすべてへ反映する。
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
