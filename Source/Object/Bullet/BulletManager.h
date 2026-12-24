#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <random>
#include <string>
#include <vector>
#include <SimpleMath.h>
#include <span>
#include "Object/Bullet/Bullet.h"

class BulletLibrary;
class ParticleEffect;
struct BulletDrawItem;

/// 場面の弾を所有し、移動・寿命・地形との命中を更新する。Game が持ち、場面の切り替えで作り直す。
/// 弾の種類と描画資源は全ての世界で共有する BulletLibrary に任せる。射手やキャラクターへの参照は持たない。
class BulletManager final
{
public:
    explicit BulletManager(BulletLibrary& library);
    ~BulletManager();
    BulletManager(const BulletManager&) = delete;
    BulletManager& operator=(const BulletManager&) = delete;

    /// 名前に対応する弾の種類。見つからなければ nullptr。
    std::shared_ptr<BulletType> FindStyle(const std::string& name) const;
    /// 位置と速度が有限で、寿命と半径が正、種類が有効の場合に弾を追加する。
    bool Spawn(const Bullet& bullet);
    void Update(float deltaTime);
#if defined(_DEBUG)
    /// デバッグ表示用に現在の弾を借りる。弾の追加・削除をまたいで保持しない。
    std::span<const Bullet> GetBullets() const { return m_Bullets; }
#endif
    void EndFrame(); // 全衝突通知が終わってから弾を回収する。
    /// 飛んでいる弾をすべて消す。演出の開始で使う。
    void Clear() { m_Bullets.clear(); }
    /// 不透明な弾を描き、深度を書く。不透明なオブジェクトの直後に呼ぶ。
    void DrawOpaque();
    /// 加算と半透明の弾を描く。深度は読むだけなので、不透明な物を全て描いた後に呼ぶ。
    void DrawTranslucent();

private:
    /// 今の弾を、描画へ渡す値の並びにする。
    std::span<const BulletDrawItem> MakeDrawItems();
    Bullet* FindBullet(ColliderId id);
    /// 種類の命中特效を位置に出す。共有の種類の発射元はこの世界で初回だけ作る。
    /// direction は効果の局所 +X を向ける正規化済みの向き。inheritedVelocity は各発射元の inheritVelocity の割合で粒子の初速へ足す。
    void EmitHitEffect(BulletType& type, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& direction, const DirectX::SimpleMath::Vector3& inheritedVelocity);
    BulletLibrary& m_Library;
    std::vector<Bullet> m_Bullets;
    std::vector<BulletDrawItem> m_DrawItems;
    std::unordered_map<const BulletType*, std::shared_ptr<ParticleEffect>> m_HitEffects;
    std::uint32_t m_HitEffectRevision = 0;
    std::mt19937 m_Random{std::random_device{}()};
};
