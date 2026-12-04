#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Projectiles/BulletRenderer.h"
#include "Object/Character/CharacterFaction.h"
#include "Collision/Collider.h"
#include "Object/Projectile/Definition/BulletStyleSettings.h"
#include "Graphics/Particles/ParticleEffectData.h"

class ParticleEmitter;
class CollisionSystem;

// 世界を飛ぶ弾一発の状態。距離はワールド単位、時間は秒。外見は StyleIndex で選ぶ。
struct Bullet
{
    DirectX::SimpleMath::Vector3 Position{};
    DirectX::SimpleMath::Vector3 Velocity{};
    float RemainingSeconds = 0.0f;
    float Radius = 0.0f;
    std::uint32_t StyleIndex = 0;
    // 外見の色に掛ける倍率。
    float Intensity = 1.0f;
    // 模様の流れに使う秒数。Spawn が弾ごとにずらし、Update が進める。
    float AnimationTime = 0.0f;
    AttackSettings Attack{};
    CharacterFaction Faction = CharacterFaction::Neutral;
    ColliderId AttackId = 0;
    struct EvadedTarget
    {
        std::uint64_t ObjectId = 0;
        bool IsDamageIgnored = false;
    };
    std::vector<EvadedTarget> JustEvadedTargets;
    bool IsCharacterHit = false; // 地形より手前でキャラクターに当たった。地形の命中特效を重ねない。
};

// 現在の世界の弾を所有し、移動・寿命・地形との命中を更新する。描画は BulletRenderer に任せる。
// 射手やキャラクターへの参照は持たず、オブジェクトの集合とは別に管理する。
class BulletManager final
{
public:
    static std::shared_ptr<BulletManager> GetInstance();
    ~BulletManager();
    BulletManager(const BulletManager&) = delete;
    BulletManager& operator=(const BulletManager&) = delete;

    // 外見の設定ファイルを読み、描画資源を作る。失敗時は種類が空のままで、弾を作れない。
    bool Initialize(std::string& error);
    void Shutdown();
    // 場面の切り替え時に全弾を消す。外見の種類は残す。
    void Clear();
    // 名前に対応する外見の番号。見つからなければ std::nullopt。
    std::optional<std::uint32_t> FindStyle(const std::string& name) const;
    // 不正な値の弾は作らない。
    void Spawn(const Bullet& bullet);
    void RecordJustEvade(ColliderId attackId, std::uint64_t targetId, bool isDamageIgnored);
    void Update(float deltaTime);
    void EndFrame(); // 全衝突通知が終わってから弾を回収する。
    // 不透明な弾を描き、深度を書く。不透明なオブジェクトの直後に呼ぶ。
    void DrawOpaque();
    // 加算と半透明の弾を描く。深度は読むだけなので、不透明な物を全て描いた後に呼ぶ。
    void DrawTranslucent();

private:
    // 地形との照合と命中判定の提出先。共用 Manager 同士なので、弾の集合より長く生きる。
    explicit BulletManager(CollisionSystem& collision);
    CollisionSystem& m_Collision;
    Bullet* FindBullet(ColliderId id);
    // 種類の命中特效を位置に出す。粒子の発射元は場面ごとに初回だけ作る。
    // direction は効果の局所 +X を向ける正規化済みの向き。inheritedVelocity は各層の inheritVelocity の割合で粒子の初速へ足す。
    void EmitHitEffect(std::uint32_t styleIndex, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& direction, const DirectX::SimpleMath::Vector3& inheritedVelocity);
    // 指定した重ね方の弾だけを描画用の配列へ集める。
    void CollectInstances(BulletBlendMode blendMode);
    std::vector<BulletStyleSettings> m_Styles;
    std::vector<Bullet> m_Bullets;
    // 描画用の配列は毎フレーム作り直し、容量だけを使い回す。
    std::vector<BulletInstanceData> m_Instances;
    BulletRenderer m_Renderer;
    // 種類と同じ添字。エフェクト名が空の種類は Layers が空。
    std::vector<ParticleEffectData> m_HitEffects;
    // ParticleManager::Clear で発射元が無効になるため、Clear で捨てて次の命中で作り直す。
    std::vector<std::unique_ptr<ParticleEmitter>> m_HitEmitters;
    std::mt19937 m_Random{std::random_device{}()};
};
