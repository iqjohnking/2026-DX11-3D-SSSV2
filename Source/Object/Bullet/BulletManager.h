#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <random>
#include <string>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Bullets/BulletRenderer.h"
#include "Object/Bullet/Bullet.h"

/// 現在の世界の弾を所有し、移動・寿命・地形との命中を更新する。描画は BulletRenderer に任せる。
/// 射手やキャラクターへの参照は持たず、オブジェクトの集合とは別に管理する。
class BulletManager final
{
public:
    static std::shared_ptr<BulletManager> GetInstance();
    ~BulletManager();
    BulletManager(const BulletManager&) = delete;
    BulletManager& operator=(const BulletManager&) = delete;

    /// 弾の外見・命中エフェクトを読み込み、描画資源を用意する。失敗時はそれまでの設定と資源を保持する。
    bool Initialize(std::string& error);
    void Shutdown();
    /// 場面の切り替え時に全弾を消す。外見の種類は残す。
    void Clear();
    /// 名前に対応する弾の種類。見つからなければ nullptr。
    std::shared_ptr<BulletType> FindStyle(const std::string& name) const;
    /// 位置と速度が有限で、寿命と半径が正、種類が有効の場合に弾を追加する。
    bool Spawn(const Bullet& bullet);
    void RecordJustEvade(ColliderId attackId, std::uint64_t targetId, bool isDamageIgnored);
    void Update(float deltaTime);
#if defined(_DEBUG)
    /// デバッグ表示用に現在の弾を借りる。弾の追加・削除をまたいで保持しない。
    std::span<const Bullet> GetBullets() const { return m_Bullets; }
#endif
    void EndFrame(); // 全衝突通知が終わってから弾を回収する。
    /// 不透明な弾を描き、深度を書く。不透明なオブジェクトの直後に呼ぶ。
    void DrawOpaque();
    /// 加算と半透明の弾を描く。深度は読むだけなので、不透明な物を全て描いた後に呼ぶ。
    void DrawTranslucent();

private:
    BulletManager();
    Bullet* FindBullet(ColliderId id);
    /// 種類の命中特效を位置に出す。粒子の発射元は場面ごとに初回だけ作る。
    /// direction は効果の局所 +X を向ける正規化済みの向き。inheritedVelocity は各発射元の inheritVelocity の割合で粒子の初速へ足す。
    void EmitHitEffect(BulletType& type, const DirectX::SimpleMath::Vector3& position,
        const DirectX::SimpleMath::Vector3& direction, const DirectX::SimpleMath::Vector3& inheritedVelocity);
    std::unordered_map<std::string, std::shared_ptr<BulletType>> m_Types;
    std::vector<Bullet> m_Bullets;
    BulletRenderer m_Renderer;
    std::mt19937 m_Random{std::random_device{}()};
};
