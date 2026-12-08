#include "Object/Character/Lucian/Effects/LucianActionEffects.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Object/Transform.h"

using namespace DirectX::SimpleMath;

namespace
{
    // エフェクトを所有するAction・Phaseが、現在の番号から外れたか。Phase番号 0 はAction全体が所有する。
    bool IsEffectExpired(std::uint64_t ownerActionSerial, std::uint64_t ownerPhaseSerial, std::uint64_t currentActionSerial, std::uint64_t currentPhaseSerial)
    {
        // Actionが変わった場合は期限切れ。
        if (ownerActionSerial != currentActionSerial)
        {
            return true;
        }
        // Phaseが指定されている場合、Phaseが変わったら期限切れ。
        if (ownerPhaseSerial != 0 && (ownerPhaseSerial != currentPhaseSerial))
        {
            return true;
        }
        return false;
    }
}

// ===== 準備 =====

LucianActionEffects::LucianActionEffects() = default;
LucianActionEffects::~LucianActionEffects() = default;
LucianActionEffects::LucianActionEffects(LucianActionEffects&&) noexcept = default;
LucianActionEffects& LucianActionEffects::operator=(LucianActionEffects&&) noexcept = default;

bool LucianActionEffects::Initialize(const LucianActionSettingsSet& actionSettingsSet, std::string& error)
{
    if (!LucianDataLoader::ValidateEventResources(actionSettingsSet, error)) return false;

    EffectPool eventEffects;
    std::map<std::string, std::unique_ptr<ParticleEffect>> footstepDust;
    for (const LucianActionSettings& actionSettings : actionSettingsSet.GetAllActionSettings())
    {
        std::map<std::string, std::size_t> countsInAction;
        // 一つのActionの中で同じ名前を使う数だけ発射元を用意する。
        const auto addEffect = [&](const std::string& name)
        {
            std::vector<std::unique_ptr<ParticleEffect>>& effects = eventEffects[name];
            if (++countsInAction[name] <= effects.size()) return true;

            ParticleEffectData data;
            std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
            if (!ParticleEffectLoader::Load(name, data, error) || !effect->Initialize(data, error))
            {
                error = "Lucian event Effect:" + name + ": " + error;
                return false;
            }
            effects.push_back(std::move(effect));
            return true;
        };
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            if (GetLucianActionEventKind(event.Name) == LucianActionEventKind::Effect &&
                !addEffect(std::string(GetLucianActionEventResourceName(event.Name)))) return false;

            if (!event.FootstepDust.empty() && !footstepDust.contains(event.FootstepDust))
            {
                ParticleEffectData data;
                std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
                if (!ParticleEffectLoader::Load(event.FootstepDust, data, error) || !effect->Initialize(data, error))
                {
                    error = "Lucian footstep dust " + event.FootstepDust + ": " + error;
                    return false;
                }
                footstepDust.emplace(event.FootstepDust, std::move(effect));
            }
        }
        // 溜めを放した後の詰め寄りの間に出すエフェクトも、イベントと同じ発射元から出す。
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!level.RushEffect.empty() && !addEffect(level.RushEffect)) return false;
        }
    }
    m_EffectPool = std::move(eventEffects);
    m_FootstepDust = std::move(footstepDust);
    return true;
}

ParticleEffect* LucianActionEffects::FindFootstepDust(const std::string& name) const
{
    const auto found = m_FootstepDust.find(name);
    return (found != m_FootstepDust.end()) ? found->second.get() : nullptr;
}

// ===== 毎フレーム =====

void LucianActionEffects::Update(std::span<const LucianActionController::EffectStart> starts, std::uint64_t actionSerial,
    std::uint64_t phaseSerial, const Transform& transform, const LucianSword& sword, float deltaTime)
{
    // 所有するAction・Phaseが終わったエフェクトを止めて一覧から外す。
    // Phase だけが終わったものは lingerSeconds の間は発射を続ける。Action が変わったとき（中断を含む）は続けない。
    for (std::vector<ActiveEffect>::iterator it = m_ActiveEffects.begin(); it != m_ActiveEffects.end();)
    {
        if (it->Effect && !IsEffectExpired(it->ActionSerial, it->PhaseSerial, actionSerial, phaseSerial))
        {
            ++it;
            continue;
        }
        if (it->Effect && it->ActionSerial == actionSerial && it->LingerSeconds > 0.0f)
        {
            it->ExpiredSeconds += deltaTime;
            if (it->ExpiredSeconds < it->LingerSeconds)
            {
                ++it;
                continue;
            }
        }
        if (it->Effect)
        {
            it->Effect->Stop();
        }
        it = m_ActiveEffects.erase(it);
    }
    const Matrix world = transform.GetMatrix();
    // 発射の向きは主役の向き。出現範囲と初速度が主役の前後左右に沿う。
    const Vector3& rotationAngles = transform.GetRotation();
    const Quaternion characterRotation = Quaternion::CreateFromYawPitchRoll(rotationAngles.y, rotationAngles.x, rotationAngles.z);
    // 貼り付け先ごとの発射位置と向き。剣に貼るものは、剣の最新の姿勢に追従する。
    const auto resolvePose = [&](LucianEffectAttach attach, const Vector3& offset, Vector3& outPosition, Quaternion& outRotation)
    {
        if (attach == LucianEffectAttach::Sword)
        {
            sword.GetEffectPose(offset, outPosition, outRotation);
            return;
        }
        outPosition = Vector3::Transform(offset, world);
        outRotation = characterRotation;
    };
    for (const LucianActionController::EffectStart& start : starts)
    {
        const EffectPool::iterator found = m_EffectPool.find(start.EffectName);
        if (found == m_EffectPool.end())
        {
            continue;
        }
        // 使用中でない発射元を使う。同名のエフェクトを重ねても、位置と発射を取り合わない。
        ParticleEffect* idleEffect = nullptr;
        for (const std::unique_ptr<ParticleEffect>& candidate : found->second)
        {
            const bool isInUse = std::any_of(m_ActiveEffects.begin(), m_ActiveEffects.end(),
                [&candidate](const ActiveEffect& active) { return active.Effect == candidate.get(); });
            if (candidate && !isInUse)
            {
                idleEffect = candidate.get();
                break;
            }
        }
        if (!idleEffect)
        {
            continue;
        }
        ParticleEffect& effect = *idleEffect;
        Vector3 position;
        Quaternion rotation;
        resolvePose(start.Attach, start.Offset, position, rotation);
        effect.SetRotation(rotation);
        effect.Play(position);
        // 一回きりのエフェクトも所有者が終わるまで位置を更新し、followSeconds の発射元の粒子を主役へ追従させる。
        // 同じフレームで要求元のPhaseが終わっていれば、開始時の発射だけにする（lingerSeconds があれば続ける）。
        if (IsEffectExpired(start.ActionSerial, start.PhaseSerial, actionSerial, phaseSerial) && start.LingerSeconds <= 0.0f)
        {
            effect.Stop();
        }
        else
        {
            m_ActiveEffects.push_back({&effect, start.Offset, start.ActionSerial, start.PhaseSerial, start.Attach, start.LingerSeconds, 0.0f});
        }
    }
    for (const ActiveEffect& active : m_ActiveEffects)
    {
        if (active.Effect)
        {
            Vector3 position;
            Quaternion rotation;
            resolvePose(active.Attach, active.Offset, position, rotation);
            active.Effect->SetPosition(position);
            active.Effect->SetRotation(rotation);
        }
    }
}

// ===== 終了 =====

void LucianActionEffects::Stop()
{
    for (const ActiveEffect& active : m_ActiveEffects)
    {
        if (active.Effect)
        {
            active.Effect->Stop();
        }
    }
    m_ActiveEffects.clear();
}
