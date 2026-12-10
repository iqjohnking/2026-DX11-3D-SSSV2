#pragma once

#include <memory>
#include <string>
#include <vector>
#include "Camera/CameraInteractionSettings.h"
#include "Collision/Collider.h"
#include "Graphics/Bullets/BulletStyleSettings.h"
#include "Graphics/Particles/ParticleEffectData.h"
#include "Object/Character/CharacterFaction.h"
#include "Object/Transform.h"

class ParticleEffect;
class Shader;
class StaticModel;

/// 弾種ごとに共有する描画資源。
struct BulletAppearance
{
    std::shared_ptr<const StaticModel> Model;
    std::shared_ptr<const Shader> ModelShader;
    bool IsAvailable = false;
    /// 光弾の描画設定を参照するためのインデックス。
    std::uint32_t OrbStyleIndex = 0;
    BulletBlendMode BlendMode = BulletBlendMode::Opaque;
};

/// 発射元が選ぶ外見と命中時の動作。所属は発射ごとに決まる。
struct BulletType
{
    std::shared_ptr<BulletAppearance> Appearance;
    bool CanTriggerJustEvade = false;
    std::string HitSound;
    ParticleEffectData HitEffectData;
    std::shared_ptr<ParticleEffect> HitEffect;
};

/// 世界を飛ぶ弾一発の状態。距離はワールド単位、時間は秒。種類の資源は発射元や他の弾と共有する。
struct Bullet
{
    TransformNode Pose;
    DirectX::SimpleMath::Vector3 Velocity{};
    float RemainingSeconds = 0.0f;
    float Radius = 0.0f;
    /// ローカル半径にワールドの最大軸スケールを掛けた半径を返す。
    float GetWorldRadius() const { return Radius * Pose.GetWorldTransform().GetLargestScale(); }
    std::shared_ptr<BulletType> Type;
    CameraInteractionSettings CameraInteraction;
    /// 外見の色に掛ける倍率。
    float Intensity = 1.0f;
    /// 模様の流れに使う秒数。Spawn が弾ごとにずらし、Update が進める。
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
