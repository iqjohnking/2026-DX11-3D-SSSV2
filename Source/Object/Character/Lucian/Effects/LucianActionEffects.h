#pragma once

#include <cstdint>
#if defined(_DEBUG)
#include <functional>
#endif
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include <SimpleMath.h>

#include "Object/Character/Lucian/Action/LucianActionController.h"

class ParticleEffect;
class Transform;
class LucianSword;

/// Action の Effect: イベント（と重攻撃の詰め寄り）が出す粒子エフェクト。発射元を前もって作り、使用中のものの位置と寿命を管理する。
/// LucianActionController の開始要求を受けて、発射元を主役か剣に追従させる。
/// 動作が終わると発射を止める。段階だけが終わった場合は設定された余韻の間だけ発射を続ける。
class LucianActionEffects final
{
public:
    LucianActionEffects();
    ~LucianActionEffects();
    LucianActionEffects(LucianActionEffects&&) noexcept;
    LucianActionEffects& operator=(LucianActionEffects&&) noexcept;

    /// エフェクト名と追従先ごとに、一つの動作に設定された使用箇所の最大数だけ発射元を作る。詰め寄り用の設定も数え、すべて作れた場合に置き換える。
    bool Initialize(const LucianActionSettingsSet& actionSettingsSet, std::string& error);

    /// starts は今フレームに始まったエフェクト、actionSerial・phaseSerial は今の Action・Phase の番号。
    /// 剣に貼るものは剣の最新の姿勢を使うので、剣の更新の後に呼ぶ。
    void Update(std::span<const LucianActionController::EffectStart> starts, std::uint64_t actionSerial, std::uint64_t phaseSerial,
        const Transform& transform, const LucianSword& sword, float deltaTime);
    /// 使用中のエフェクトをすべて止める。
    void Stop();

    /// 接地イベントで使う発射元を取得する。粒子を出さないイベントでは nullptr。
    ParticleEffect* FindFootstepDust(const std::string& name) const;
#if defined(_DEBUG)
    /// 作り終えた発射元を、改名後の名前で引けるようにする。再生中の粒子はそのまま続く。
    void RenameEffects(const std::function<void(std::string& effectName)>& rename);
#endif

private:
    // 剣の局所座標で動く粒子と、世界座標で動く粒子は発射元を共有しない。
    using EffectKey = std::pair<std::string, LucianEffectAttach>;
    using EffectPool = std::map<EffectKey, std::vector<std::unique_ptr<ParticleEffect>>>;
    // 使用中の効果（循環・一回きりとも）。毎フレーム位置を合わせ、所有するAction・Phaseが終わったら止めて外す。エフェクトは m_EffectPool が所有する。
    struct ActiveEffect
    {
        ParticleEffect* Effect = nullptr;
        DirectX::SimpleMath::Vector3 Offset{};
        std::uint64_t ActionSerial = 0;
        std::uint64_t PhaseSerial = 0;
        LucianEffectAttach Attach = LucianEffectAttach::Character;
        float LingerSeconds = 0.0f;
        // 所有する Phase が終わってからの経過（ゲーム時間）。LingerSeconds に達したら止める。
        float ExpiredSeconds = 0.0f;
    };

    EffectPool m_EffectPool;
    std::map<std::string, std::unique_ptr<ParticleEffect>> m_FootstepDust;
    std::vector<ActiveEffect> m_ActiveEffects;
};
