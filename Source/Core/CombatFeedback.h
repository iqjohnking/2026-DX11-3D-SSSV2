#pragma once

#include <SimpleMath.h>

#include "Graphics/Passes/PostProcess/RipplePass.h"
#include "Graphics/Passes/PostProcess/ScreenGlitchPass.h"

class Camera;
class CharacterBase;
struct HitInfo;

/// 命中・撃破・ジャスト回避の手応え（時間停止、振動、画面の乱れ、ぼかし、鏡頭の揺れ）をまとめて出す窓口。
/// 戦う側は起きた出来事を On* で知らせるだけで、どの効果を出すかはここが決める。進行と描画への受け渡しは Game が行う。
/// 効果ごとの計算と設定は HitStop、HitVibration、PlayerHitFeedback、SwordKillFeedback、JustEvadeFeedback が持つ。
struct CombatFeedback
{
    /// 全ての効果の設定を読む。読めない効果は理由をデバッグ出力へ書き、無効のまま続ける。
    static void LoadSettings();
    /// 出している効果を全て止める。場面を片付ける時に呼ぶ。
    static void Clear();

    // ----- 出来事 -----

    /// 体力が減った後に呼ぶ。victim が倒れていれば、この一撃で倒したとみなす。
    static void OnHit(const CharacterBase& victim, const HitInfo& hit);
    /// 主役が剣で敵を倒した。swingDirection はワールド座標の剣の振りの向き。
    static void OnSwordKill(const DirectX::SimpleMath::Vector3& swingDirection);
    /// 攻撃をガードした。isJust はジャストパリィか。
    static void OnGuard(bool isJust);
    /// ジャスト回避に成功した。worldPosition は波紋の中心にする主役の位置。
    static void OnJustEvade(const DirectX::SimpleMath::Vector3& worldPosition);

    // ----- 毎フレーム。暫停中は呼ばない -----

    /// 世界の更新より先に呼び、このフレームの命中が始める効果を始めから減らさない。
    /// isSlowMotion はジャスト回避・ジャストパリィのスロー中か。
    static void UpdateBeforeWorld(float realDeltaTime, bool isSlowMotion);
    static void UpdateAfterWorld(float realDeltaTime);
    /// 命中の時間停止で世界を止めているか。止めている間は、世界の更新の代わりに TickWorldStop を呼ぶ。
    static bool IsWorldStopped();
    static void TickWorldStop(float realDeltaTime);

    // ----- 出力 -----

    /// ゲームパッドの振動。x は重く響く側、y は細かく速い側のモーターの強さ。
    static DirectX::SimpleMath::Vector2 GetVibration();
    static ScreenGlitchParameters GetGlitch();
    static RippleParameters GetRipple(const Camera& camera, float width, float height);
    static float GetRadialBlurStrength();
    /// HUD の揺れ。screenHeight の画面でのピクセル。
    static DirectX::SimpleMath::Vector2 GetHudOffset(float screenHeight);
};
