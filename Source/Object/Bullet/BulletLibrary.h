#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include "Graphics/Bullets/BulletRenderer.h"
#include "Object/Bullet/Bullet.h"

/// 弾の種類（外見・命中特效の設定）と描画資源を持つ。Game が起動から終了まで持ち、全ての世界で共有する。
/// 飛んでいる弾は持たない。弾は世界の BulletManager が持つ。
class BulletLibrary final
{
public:
    BulletLibrary() = default;
    BulletLibrary(const BulletLibrary&) = delete;
    BulletLibrary& operator=(const BulletLibrary&) = delete;

    /// 弾の外見・命中エフェクトを読み込み、描画資源を用意する。失敗時はそれまでの設定と資源を保持する。
    /// 消えた種類は外見を使えない状態にし、飛んでいる弾は世界の BulletManager が回収する。
    bool Initialize(std::string& error);
    void Shutdown();
    /// 名前に対応する弾の種類。見つからなければ nullptr。
    std::shared_ptr<BulletType> FindStyle(const std::string& name) const;
#if defined(_DEBUG)
    /// 種類の名前だけを付け替える。撃つ側も飛んでいる弾も、同じ種類を参照し続ける。
    void RenameStyles(const std::function<void(std::string& name)>& rename);
#endif
    /// 読み直しのたびに増える。世界側が種類ごとに作った命中特效を作り直す目安。
    std::uint32_t GetRevision() const { return m_Revision; }
    void DrawOpaque(std::span<const BulletDrawItem> bullets) { m_Renderer.DrawOpaque(bullets); }
    void DrawTranslucent(std::span<const BulletDrawItem> bullets) { m_Renderer.DrawTranslucent(bullets); }

private:
    std::unordered_map<std::string, std::shared_ptr<BulletType>> m_Types;
    BulletRenderer m_Renderer;
    std::uint32_t m_Revision = 0;
};
