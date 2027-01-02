#pragma once

#include <array>
#include <cstddef>
#include <iterator>
#include <string_view>
#include "Object/Character/Lucian/Action/LucianActionSettings.h"

/// Lucian のAction設定・Action状態・Animationの唯一の一覧。
/// 読み込み・保存・検証・F3・分類はすべてこの表から決める。各所で一覧を書き直さない。
/// 動作の追加には、状態と分類の表に加え、開始・更新処理と lucian.json の接続規則も必要。
namespace LucianActionTable
{
    using SettingsMember = LucianActionSettings LucianActionSettingsSet::*;
    using AnimationMember = LucianAnimationDefinition LucianAnimationDefinitionSet::*;

    // ===== Action設定（assets/settings/lucian.json の actions） =====
    /// 状態と一対一ではない。Walk／Jog／Run は Locomotion の歩法、AirIdle／Land は空中・着地の通常状態の設定。
    struct ActionSettingsEntry
    {
        // JSON の鍵名と F3 の表示名。
        const char* Name;
        SettingsMember Settings;
        // Animationごとの Playback を、このActionのPhaseから探すか。二段ジャンプは JumpStart の素材を再利用するため対象外。
        // 同じ素材を使うActionが複数あるときは、この表で先にあるActionの設定を使う。
        bool IsAnimationPlaybackSource;
    };

    inline constexpr ActionSettingsEntry kActionSettings[] =
    {
        {"Idle", &LucianActionSettingsSet::Idle, true},
        {"CombatIdle", &LucianActionSettingsSet::CombatIdle, true},
        {"Walk", &LucianActionSettingsSet::Walk, true},
        {"Jog", &LucianActionSettingsSet::Jog, true},
        {"Run", &LucianActionSettingsSet::Run, true},
        {"RunTurn180", &LucianActionSettingsSet::RunTurn180, true},
        {"DashForward", &LucianActionSettingsSet::DashForward, true},
        {"DashBackward", &LucianActionSettingsSet::DashBackward, true},
        {"AirDashForward", &LucianActionSettingsSet::AirDashForward, false},
        {"AirDashBackward", &LucianActionSettingsSet::AirDashBackward, false},
        {"AttackA", &LucianActionSettingsSet::AttackA, true},
        {"AttackB", &LucianActionSettingsSet::AttackB, true},
        {"AttackC", &LucianActionSettingsSet::AttackC, true},
        {"JumpStart", &LucianActionSettingsSet::JumpStart, true},
        {"AirIdle", &LucianActionSettingsSet::AirIdle, true},
        {"Land", &LucianActionSettingsSet::Land, true},
        {"RunToStop", &LucianActionSettingsSet::RunToStop, true},
        {"DoubleJump", &LucianActionSettingsSet::DoubleJump, false},
        {"HeavyAttack", &LucianActionSettingsSet::HeavyAttack, true},
        {"AirHeavyAttack", &LucianActionSettingsSet::AirHeavyAttack, true},
        {"AirAttack", &LucianActionSettingsSet::AirAttack, true},
        {"AirAttackB", &LucianActionSettingsSet::AirAttackB, true},
        {"AirAttackC", &LucianActionSettingsSet::AirAttackC, true},
        {"SpinAttack", &LucianActionSettingsSet::SpinAttack, true},
        {"DroneHold", &LucianActionSettingsSet::DroneHold, true},
        {"Dead", &LucianActionSettingsSet::Dead, true},
        {"JustEvade", &LucianActionSettingsSet::JustEvade, true},
        {"JustEvadeAttack", &LucianActionSettingsSet::JustEvadeAttack, true},
        {"AirJustEvadeAttack", &LucianActionSettingsSet::AirJustEvadeAttack, false},
        {"JustEvadeWarp", &LucianActionSettingsSet::JustEvadeWarp, false},
        {"DroneBeam", &LucianActionSettingsSet::DroneBeam, true},
        {"AirDroneBeam", &LucianActionSettingsSet::AirDroneBeam, true},
        {"LaunchAttack", &LucianActionSettingsSet::LaunchAttack, true},
        {"LaunchRiseAttack", &LucianActionSettingsSet::LaunchRiseAttack, true},
        {"SlamAttack", &LucianActionSettingsSet::SlamAttack, true},
        {"Guard", &LucianActionSettingsSet::Guard, true},
        {"JustParry", &LucianActionSettingsSet::JustParry, false},
        {"ParryCounter", &LucianActionSettingsSet::ParryCounter, false},
    };

    // ===== 攻撃判定の形 =====
    /// Sword は剣身のカプセル。SpinArea は体の高さの縦カプセル、CounterArea は足元を中心とする縦カプセル（大きさは反撃の浮遊設定）。
    /// 本体の剣を振る形（Sword・SpinArea）だけが剣の軌跡を引く。範囲の形は判定窓を開くたびに命中記録を消し、多段で当たる。
    /// Beam は子機の砲口から伸びるカプセルで、一回の Action で同じ相手に一度だけ当たる。
    enum class LucianAttackShape { None, Sword, SpinArea, CounterArea, AirCounterArea, Beam };
    constexpr bool IsAreaShape(LucianAttackShape shape) { return shape == LucianAttackShape::SpinArea || shape == LucianAttackShape::CounterArea || shape == LucianAttackShape::AirCounterArea; }
    constexpr bool IsSwordSwung(LucianAttackShape shape) { return shape == LucianAttackShape::Sword || shape == LucianAttackShape::SpinArea; }

    // ===== Action状態（LucianActionState と同じ順で、全ての値を一行ずつ） =====
    struct ActionStateEntry
    {
        LucianActionState ActionState;
        // 接続規則の移り先（JSON の target）として書く名前。
        const char* Name;
        // 状態が使うAction設定。汎用設定を持たない状態は nullptr。
        SettingsMember Settings;
        // 自身で終わりを決める。通常移動の状態選択に上書きされない。
        bool IsExclusive;
        // 空中で進み、離地しても終わらない（Phaseや終了は接地で決める）。
        bool IsAirAction;
        // HitboxOn で開く攻撃判定の形。None は攻撃Actionではない。
        LucianAttackShape AttackShape;
        // 接続規則の移り先（target）にできる。通常状態（待機・空中・着地）は自動で選ばれるため対象外。
        bool IsTransitionTarget;
    };

    inline constexpr ActionStateEntry kActionStates[] =
    {
        // 状態                               名前                          Action設定                                    排他    空中    攻撃の形    目標
        {LucianActionState::Locomotion,     "Locomotion",     &LucianActionSettingsSet::Idle,           false, false, LucianAttackShape::None, false},
        {LucianActionState::CombatIdle,     "CombatIdle",     &LucianActionSettingsSet::CombatIdle,     false, false, LucianAttackShape::None, false},
        {LucianActionState::RunTurn180,     "RunTurn180",     &LucianActionSettingsSet::RunTurn180,     true,  false, LucianAttackShape::None, true},
        {LucianActionState::DashForward,    "DashForward",    &LucianActionSettingsSet::DashForward,    true,  false, LucianAttackShape::None, true},
        {LucianActionState::DashBackward,   "DashBackward",   &LucianActionSettingsSet::DashBackward,   true,  false, LucianAttackShape::None, true},
        {LucianActionState::AttackA,        "AttackA",        &LucianActionSettingsSet::AttackA,        true,  false, LucianAttackShape::Sword,  true},
        {LucianActionState::AttackB,        "AttackB",        &LucianActionSettingsSet::AttackB,        true,  false, LucianAttackShape::Sword,  true},
        {LucianActionState::AttackC,        "AttackC",        &LucianActionSettingsSet::AttackC,        true,  false, LucianAttackShape::Sword,  true},
        {LucianActionState::HeavyAttack,    "HeavyAttack",    &LucianActionSettingsSet::HeavyAttack,    true,  false, LucianAttackShape::Sword,  true},
        {LucianActionState::AirHeavyAttack, "AirHeavyAttack", &LucianActionSettingsSet::AirHeavyAttack, true,  true,  LucianAttackShape::Sword,  true},
        {LucianActionState::AirAttack,      "AirAttack",      &LucianActionSettingsSet::AirAttack,      true,  true,  LucianAttackShape::Sword,  true},
        {LucianActionState::AirAttackB,     "AirAttackB",     &LucianActionSettingsSet::AirAttackB,     true,  true,  LucianAttackShape::Sword,  true},
        {LucianActionState::AirAttackC,     "AirAttackC",     &LucianActionSettingsSet::AirAttackC,     true,  true,  LucianAttackShape::Sword,  true},
        {LucianActionState::SpinAttack,     "SpinAttack",     &LucianActionSettingsSet::SpinAttack,     true,  false, LucianAttackShape::SpinArea,  true},
        {LucianActionState::JumpStart,      "JumpStart",      &LucianActionSettingsSet::JumpStart,      false, false, LucianAttackShape::None, true},
        {LucianActionState::Airborne,       "Airborne",       &LucianActionSettingsSet::AirIdle,        false, false, LucianAttackShape::None, false},
        {LucianActionState::Landing,        "Landing",        &LucianActionSettingsSet::Land,           false, false, LucianAttackShape::None, false},
        {LucianActionState::DoubleJump,     "DoubleJump",     &LucianActionSettingsSet::DoubleJump,     false, false, LucianAttackShape::None, true},
        {LucianActionState::DroneHold,        "DroneHold",        &LucianActionSettingsSet::DroneHold,        true,  true,  LucianAttackShape::None, true},
        {LucianActionState::SelfDestruct,   "SelfDestruct",   nullptr,                                  false, false, LucianAttackShape::None, false},
        {LucianActionState::Dead,           "Dead",           &LucianActionSettingsSet::Dead,                                  false, false, LucianAttackShape::None, false},
        {LucianActionState::JustEvade, "JustEvade", &LucianActionSettingsSet::JustEvade, true, true, LucianAttackShape::None, true},
        {LucianActionState::JustEvadeAttack, "JustEvadeAttack", &LucianActionSettingsSet::JustEvadeAttack, true, true, LucianAttackShape::CounterArea, true},
        {LucianActionState::Run, "Run", &LucianActionSettingsSet::Run, false, false, LucianAttackShape::None, true},
        {LucianActionState::AirDashForward, "AirDashForward", &LucianActionSettingsSet::AirDashForward, true, true, LucianAttackShape::None, true},
        {LucianActionState::AirDashBackward, "AirDashBackward", &LucianActionSettingsSet::AirDashBackward, true, true, LucianAttackShape::None, true},
        {LucianActionState::AirJustEvadeAttack, "AirJustEvadeAttack", &LucianActionSettingsSet::AirJustEvadeAttack, true, true, LucianAttackShape::AirCounterArea, true},
        {LucianActionState::JustEvadeWarp, "JustEvadeWarp", &LucianActionSettingsSet::JustEvadeWarp, true, true, LucianAttackShape::None, true},
        {LucianActionState::DroneBeam, "DroneBeam", &LucianActionSettingsSet::DroneBeam, true, false, LucianAttackShape::Beam, true},
        {LucianActionState::AirDroneBeam, "AirDroneBeam", &LucianActionSettingsSet::AirDroneBeam, true, true, LucianAttackShape::Beam, true},
        {LucianActionState::LaunchAttack, "LaunchAttack", &LucianActionSettingsSet::LaunchAttack, true, false, LucianAttackShape::Sword, true},
        {LucianActionState::LaunchRiseAttack, "LaunchRiseAttack", &LucianActionSettingsSet::LaunchRiseAttack, true, true, LucianAttackShape::Sword, true},
        {LucianActionState::SlamAttack, "SlamAttack", &LucianActionSettingsSet::SlamAttack, true, false, LucianAttackShape::Sword, true},
        {LucianActionState::Guard, "Guard", &LucianActionSettingsSet::Guard, true, false, LucianAttackShape::None, true},
        {LucianActionState::JustParry, "JustParry", &LucianActionSettingsSet::JustParry, true, false, LucianAttackShape::None, true},
        {LucianActionState::ParryCounter, "ParryCounter", &LucianActionSettingsSet::ParryCounter, true, false, LucianAttackShape::Sword, true},
    };

    // ===== Animation（LucianAnimationState と同じ順で、全ての値を一行ずつ） =====
    struct AnimationEntry
    {
        LucianAnimationState Animation;
        // JSON の鍵名、遷移の状態名、F3 の表示名。
        const char* Name;
        AnimationMember Definition;
    };

    inline constexpr AnimationEntry kAnimations[] =
    {
        {LucianAnimationState::Idle, "Idle", &LucianAnimationDefinitionSet::Idle},
        {LucianAnimationState::CombatIdle, "CombatIdle", &LucianAnimationDefinitionSet::CombatIdle},
        {LucianAnimationState::Walk, "Walk", &LucianAnimationDefinitionSet::Walk},
        {LucianAnimationState::Jog, "Jog", &LucianAnimationDefinitionSet::Jog},
        {LucianAnimationState::Run, "Run", &LucianAnimationDefinitionSet::Run},
        {LucianAnimationState::RunTurn180, "RunTurn180", &LucianAnimationDefinitionSet::RunTurn180},
        {LucianAnimationState::DashForward, "DashForward", &LucianAnimationDefinitionSet::DashForward},
        {LucianAnimationState::DashBackward, "DashBackward", &LucianAnimationDefinitionSet::DashBackward},
        {LucianAnimationState::AttackA, "AttackA", &LucianAnimationDefinitionSet::AttackA},
        {LucianAnimationState::AttackARecovery, "AttackARecovery", &LucianAnimationDefinitionSet::AttackARecovery},
        {LucianAnimationState::AttackB, "AttackB", &LucianAnimationDefinitionSet::AttackB},
        {LucianAnimationState::AttackBRecovery, "AttackBRecovery", &LucianAnimationDefinitionSet::AttackBRecovery},
        {LucianAnimationState::AttackC, "AttackC", &LucianAnimationDefinitionSet::AttackC},
        {LucianAnimationState::JumpStart, "JumpStart", &LucianAnimationDefinitionSet::JumpStart},
        {LucianAnimationState::AirIdle, "AirIdle", &LucianAnimationDefinitionSet::AirIdle},
        {LucianAnimationState::Land, "Land", &LucianAnimationDefinitionSet::Land},
        {LucianAnimationState::HeavyAttack, "HeavyAttack", &LucianAnimationDefinitionSet::HeavyAttack},
        {LucianAnimationState::AirHeavyAttack, "AirHeavyAttack", &LucianAnimationDefinitionSet::AirHeavyAttack},
        {LucianAnimationState::SpinAttack, "SpinAttack", &LucianAnimationDefinitionSet::SpinAttack},
        {LucianAnimationState::AirAttackA, "AirAttackA", &LucianAnimationDefinitionSet::AirAttackA},
        {LucianAnimationState::AirAttackB, "AirAttackB", &LucianAnimationDefinitionSet::AirAttackB},
        {LucianAnimationState::AirAttackC, "AirAttackC", &LucianAnimationDefinitionSet::AirAttackC},
        {LucianAnimationState::AirFloat, "AirFloat", &LucianAnimationDefinitionSet::AirFloat},
        {LucianAnimationState::Dying, "Dying", &LucianAnimationDefinitionSet::Dying},
        {LucianAnimationState::JustEvade, "JustEvade", &LucianAnimationDefinitionSet::JustEvade},
        {LucianAnimationState::JustEvadeAttack, "JustEvadeAttack", &LucianAnimationDefinitionSet::JustEvadeAttack},
        {LucianAnimationState::RunToStop, "RunToStop", &LucianAnimationDefinitionSet::RunToStop},
        {LucianAnimationState::DroneBeam, "DroneBeam", &LucianAnimationDefinitionSet::DroneBeam},
        {LucianAnimationState::AirDroneBeam, "AirDroneBeam", &LucianAnimationDefinitionSet::AirDroneBeam},
        {LucianAnimationState::LaunchAttack, "LaunchAttack", &LucianAnimationDefinitionSet::LaunchAttack},
        {LucianAnimationState::LaunchRiseAttack, "LaunchRiseAttack", &LucianAnimationDefinitionSet::LaunchRiseAttack},
        {LucianAnimationState::SlamAttack, "SlamAttack", &LucianAnimationDefinitionSet::SlamAttack},
        {LucianAnimationState::Guard, "Guard", &LucianAnimationDefinitionSet::Guard},
    };

    // ===== 表の整合性（ビルド時に確認する） =====

    // 表の i 行目が enum の i 番目の値であること。状態から行を直接引くため、抜けや順序違いを許さない。
    template <typename Entry, typename Value, std::size_t Count>
    consteval bool IsOrderedByEnum(const Entry (&entries)[Count], Value Entry::* enumMember)
    {
        for (std::size_t index = 0; index < Count; ++index)
        {
            if (static_cast<std::size_t>(entries[index].*enumMember) != index)
            {
                return false;
            }
        }
        return true;
    }

    static_assert(std::size(kActionStates) == static_cast<std::size_t>(LucianActionState::Count),
        "kActionStates must have one row for every LucianActionState.");
    static_assert(IsOrderedByEnum(kActionStates, &ActionStateEntry::ActionState), "kActionStates must follow the LucianActionState order.");
    static_assert(std::size(kAnimations) == static_cast<std::size_t>(LucianAnimationState::Count),
        "kAnimations must have one row for every LucianAnimationState.");
    static_assert(IsOrderedByEnum(kAnimations, &AnimationEntry::Animation), "kAnimations must follow the LucianAnimationState order.");

    // ===== 表から作る一覧と引き方 =====

    template <typename Entry, std::size_t Count>
    consteval std::array<const char*, Count> MakeNames(const Entry (&entries)[Count])
    {
        std::array<const char*, Count> names{};
        for (std::size_t index = 0; index < Count; ++index)
        {
            names[index] = entries[index].Name;
        }
        return names;
    }

    // JSON の必須鍵の一覧。
    inline constexpr std::array<const char*, std::size(kActionSettings)> kActionSettingsNames = MakeNames(kActionSettings);
    inline constexpr std::array<const char*, std::size(kAnimations)> kAnimationNames = MakeNames(kAnimations);

    // 名前から状態を引く。見つからなければ Count。
    constexpr LucianActionState FindActionStateByName(std::string_view name)
    {
        for (const ActionStateEntry& row : kActionStates)
        {
            if (name == row.Name)
            {
                return row.ActionState;
            }
        }
        return LucianActionState::Count;
    }

    constexpr const ActionStateEntry& GetActionStateEntry(LucianActionState actionState)
    {
        return kActionStates[static_cast<std::size_t>(actionState)];
    }

    // 演出は方向入力や、ジャスト回避・ジャストパリィの成功通知を送らない。接地など再生時の条件は TryStart で判定する。
    inline bool CanPlayPresentationAction(const std::vector<LucianTransitionRule>& rules, std::string_view name)
    {
        const auto state = FindActionStateByName(name);
        if (state == LucianActionState::Count || !GetActionStateEntry(state).IsTransitionTarget) return false;
        if (state == LucianActionState::AirAttackB || state == LucianActionState::AirAttackC) return false;
        for (const auto& rule : rules)
        {
            if (rule.Target != state || rule.HasDirection.value_or(false)) continue;
            // 演出の長押しは強攻撃だけ。ジャンプを押し続ける DroneHold などは開始できない。
            if (rule.Input == LucianTransitionInput::JumpHeld || rule.Input == LucianTransitionInput::LightAttackHeld ||
                rule.Input == LucianTransitionInput::GuardHeld) continue;
            if (rule.Input == LucianTransitionInput::Move || rule.Input == LucianTransitionInput::JustEvadeSucceeded ||
                rule.Input == LucianTransitionInput::JustParrySucceeded) continue;
            return true;
        }
        return false;
    }

    constexpr const AnimationEntry& GetAnimationEntry(LucianAnimationState animationState)
    {
        return kAnimations[static_cast<std::size_t>(animationState)];
    }
}
