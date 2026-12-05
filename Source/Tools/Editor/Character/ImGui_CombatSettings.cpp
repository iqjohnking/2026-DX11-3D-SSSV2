#include "Tools/Editor/Character/ImGui_CombatSettings.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Graphics/Particles/ParticleEffectPresets.h"

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Projectile/BulletManager.h"
#include "Object/Projectile/Definition/BulletPatternLoader.h"
#include "Graphics/Projectiles/BulletStyleLoader.h"

#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"

namespace
{
    // ===== 入力欄。どの項目にも、何の値かの説明を付ける =====
    bool Float(const char* label, float& value, float speed, float minimum, float maximum, const char* format, const char* tip)
    {
        const bool isChanged = ImGui::DragFloat(label, &value, speed, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", tip);
        return isChanged;
    }

    // 設定ファイルはラジアン。画面では度で見せる。
    bool Degrees(const char* label, float& radians, float speed, float minimum, float maximum, const char* tip)
    {
        float degrees = DirectX::XMConvertToDegrees(radians);
        const bool isChanged = ImGui::DragFloat(label, &degrees, speed, minimum, maximum, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", tip);
        if (isChanged)
        {
            radians = DirectX::XMConvertToRadians(degrees);
        }
        return isChanged;
    }

    bool Int(const char* label, int& value, int minimum, int maximum, const char* tip)
    {
        const bool isChanged = ImGui::InputInt(label, &value);
        ImGui::SetItemTooltip("%s", tip);
        value = std::clamp(value, minimum, maximum);
        return isChanged;
    }

    // 1 を超える値で Bloom が光る色。
    bool HdrColor(const char* label, DirectX::SimpleMath::Vector3& color, const char* tip)
    {
        const bool isChanged = ImGui::ColorEdit3(label, &color.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        ImGui::SetItemTooltip("%s", tip);
        return isChanged;
    }

    bool Text(const char* label, std::string& value, const char* tip)
    {
        std::array<char, 260> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
        const bool isChanged = ImGui::InputText(label, buffer.data(), buffer.size());
        ImGui::SetItemTooltip("%s", tip);
        if (isChanged)
        {
            value = buffer.data();
        }
        return isChanged;
    }

    // 名前の一覧から一つ選ぶ。emptyName を渡すと「なし」も選べる。
    bool SelectName(const char* label, std::string& value, const std::vector<std::string>& names, const char* emptyName, const char* tip)
    {
        bool isChanged = false;
        const bool isOpen = ImGui::BeginCombo(label, (value.empty() && emptyName) ? emptyName : value.c_str());
        ImGui::SetItemTooltip("%s", tip);
        if (!isOpen) return false;

        if (emptyName && ImGui::Selectable(emptyName, value.empty()))
        {
            value.clear();
            isChanged = true;
        }
        for (const std::string& name : names)
        {
            if (ImGui::Selectable(name.c_str(), name == value))
            {
                value = name;
                isChanged = true;
            }
        }
        ImGui::EndCombo();
        return isChanged;
    }

    // ===== 保存と再読込 =====
    enum class FileAction { None, Save, Reload, SaveAndRestart };

    // isRestartNeeded の頁は、保存だけでは動いている敵に反映されない。作り直しまで一度に行う釦を並べる。
    FileAction DrawFileBar(const char* id, const char* scope, const char* path, bool isModified, bool isRestartNeeded)
    {
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw(id, scope, path, isModified);
        if (action == ImGui_SettingsBar::Action::Save) return FileAction::Save;

        if (action == ImGui_SettingsBar::Action::Reload) return FileAction::Reload;

        if (!isRestartNeeded) return FileAction::None;

        ImGui::PushID(id);
        const bool isRestart = ImGui::Button("Save and restart stage");
        ImGui::SetItemTooltip("敵は生成される時にだけこの設定ファイルを読む。\n保存してから場面を作り直し、今の関卡ですぐ確かめる。\n主役は開始位置へ戻り、倒した敵も元に戻る。");
        ImGui::PopID();
        ImGui::TextDisabled("Running enemies keep the old values until the stage restarts.");
        if (isRestart)
        {
            return FileAction::SaveAndRestart;
        }
        return FileAction::None;
    }

    void ShowResult(SceneEditor& editor, const std::string& error, const char* success)
    {
        editor.SetMessage((error.empty()) ? success : error);
    }

    // ===== 攻撃。受けた側の体力と反応を決める =====
    bool DrawAttack(AttackSettings& attack)
    {
        bool isChanged = Int("Damage", attack.Damage, 1, 9999, "当たった相手の体力から引く量。1 以上。");
        int strength = static_cast<int>(attack.Strength);
        const bool isStrengthChanged = ImGui::Combo("Hit strength", &strength, "None\0Light\0Medium\0Heavy\0");
        ImGui::SetItemTooltip("受けた側の反応の強さ。\nNone: 体力だけ減り、姿勢は変わらない。\nLight: その場でモデルが小さく揺れる（Shake の二項目を使う）。\n"
            "Medium: 後ろへ押し出される（Knockback の二項目を使う）。カメラも中の揺れ。\nHeavy: 押し出しに加えて上へ打ち上げる（Launch speed も使う）。カメラは大の揺れ。");
        if (isStrengthChanged)
        {
            attack.Strength = static_cast<HitStrength>(strength);
            isChanged = true;
        }
        const bool isKnockback = attack.Strength == HitStrength::Medium || attack.Strength == HitStrength::Heavy;
        ImGui::BeginDisabled(!isKnockback);
        isChanged |= Float("Knockback speed", attack.KnockbackSpeed, 0.05f, 0.0f, 100.0f, "%.2f", "押し出す水平方向の初速（ワールド単位/秒）。Medium と Heavy だけが使う。");
        isChanged |= Float("Knockback seconds", attack.KnockbackSeconds, 0.01f, 0.0f, 10.0f, "%.2f", "押し出しが続く秒数。この間、受けた側は次の行動へ移れない。Medium と Heavy だけが使う。");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(attack.Strength != HitStrength::Heavy);
        isChanged |= Float("Launch speed", attack.LaunchSpeed, 0.05f, 0.0f, 100.0f, "%.2f", "上向きの初速。0 なら水平にだけ飛ぶ。Heavy だけが使う。");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(attack.Strength != HitStrength::Light);
        isChanged |= Float("Shake distance", attack.ShakeDistance, 0.005f, 0.0f, 10.0f, "%.3f", "モデルが揺れる幅（ワールド単位）。位置は動かず、見た目だけ揺れる。Light だけが使う。");
        isChanged |= Float("Shake seconds", attack.ShakeSeconds, 0.01f, 0.0f, 10.0f, "%.2f", "モデルが揺れる秒数。Light だけが使う。");
        ImGui::EndDisabled();
        return isChanged;
    }

    // ===== 敵ロボット共通：体力、体、動き =====
    bool DrawBody(EnemyRobotData& data)
    {
        ImGui::SeparatorText("Health and body");
        bool isChanged = Int("Max health", data.MaxHealth, 1, 99999, "体力の最大値。攻撃の Damage の合計がこれに届くと倒れる。");
        isChanged |= Float("Body radius", data.Body.Radius, 0.01f, 0.01f, 100.0f, "%.2f", "体の判定円柱の半径（ワールド単位）。\n地形や他のキャラクターとぶつかる大きさと、攻撃を受ける範囲の両方に使う。");
        isChanged |= Float("Body height", data.Body.Height, 0.01f, 0.01f, 100.0f, "%.2f", "体の判定円柱の高さ（ワールド単位）。足元から上へ伸びる。");
        isChanged |= Float("Hit flash seconds", data.Body.HitFlashSeconds, 0.005f, 0.0f, 10.0f, "%.3f", "攻撃を受けた時に体が光る秒数。0 で光らない。");
        isChanged |= HdrColor("Hit flash color (linear)", data.Body.HitFlashColor, "攻撃を受けた時に体へ重ねる色（リニア RGB）。");
        isChanged |= Float("Gravity", data.Movement.Gravity, 0.1f, -200.0f, 0.0f, "%.1f", "落下の加速度（ワールド単位/秒²）。負の値で下向き。打ち上げられた後の落ちる速さが変わる。");
        isChanged |= Float("Body push weight", data.Movement.BodyPushWeight, 0.05f, 0.0f, 100.0f, "%.2f", "他のキャラクターと体が重なった時の押されにくさ。\n相手との比で押し出す量を分ける。大きいほど動かされにくく、0 は全く押されない。");
        return isChanged;
    }

    enum ActionField { kDetection = 1, kStop = 2, kSpeed = 4, kTurn = 8, kAllFields = 15 };

    // 行動ごとの四項目のうち、AI が実際に読む項目だけを fields で出す。
    bool DrawAction(const char* label, EnemyRobotActionSettings& action, int fields, const char* description)
    {
        if (!ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) return false;

        ImGui::TextDisabled("%s", description);
        bool isChanged = false;
        if (fields & kDetection)
        {
            isChanged |= Float("Detection range", action.DetectionRange, 0.1f, 0.0f, 1000.0f, "%.1f", "標的（主役）に気付く水平距離。これより遠いと追わない。");
        }
        if (fields & kSpeed)
        {
            isChanged |= Float("Speed", action.MaxSpeed, 0.05f, 0.0f, 100.0f, "%.2f", "この行動で移動する速さ（ワールド単位/秒）。0 にすると AI はこの行動を選ばない。");
        }
        if (fields & kTurn)
        {
            isChanged |= Degrees("Turn speed (deg/sec)", action.TurnSpeed, 1.0f, 0.0f, 3600.0f, "この行動の間に標的へ向き直る速さ。0 なら向きを変えない。");
        }
        if (fields & kStop)
        {
            isChanged |= Float("Stop distance", action.StopDistance, 0.01f, 0.0f, 1000.0f, "%.2f", "標的へこの距離まで近づいたら止まる。体がめり込まない間合いにする。");
        }
        ImGui::TreePop();
        return isChanged;
    }

    template <typename T>
    struct Draft
    {
        T Data{};
        bool IsLoaded = false;
        bool IsModified = false;
        std::string Error;
    };

    void ShowLoadError(const std::string& error)
    {
        ImGui::TextColored(ImGui_SettingsBar::kUnsavedColor, "Cannot read the settings file. Fix it, then press Reload.");
        ImGui::TextWrapped("%s", error.c_str());
    }

    // ===== 近戦ロボット =====
    Draft<EnemyRobotData> s_Melee;

    // ===== 遠距離ロボット =====
    struct RangedData
    {
        EnemyRobotData Character;
        EnemyRobotShootingSettings Shooting;
    };
    Draft<RangedData> s_Ranged;

    // ===== 敵のアニメーション =====
    Draft<EnemyRobotAnimationDefinitionSet> s_Animations;

    // ===== 弾 =====
    struct BulletData
    {
        std::vector<BulletPatternSettings> Patterns;
        std::vector<BulletStyleSettings> Styles;
        std::vector<std::string> EffectNames;
    };
    Draft<BulletData> s_Bullets;

    void LoadBullets(SceneEditor& editor)
    {
        Draft<BulletData> loaded;
        loaded.IsLoaded = true;
        if (!BulletPatternLoader::LoadAll(loaded.Data.Patterns, loaded.Error) || !BulletStyleLoader::Load(loaded.Data.Styles, loaded.Error))
        {
            if (!s_Bullets.IsLoaded)
            {
                s_Bullets = std::move(loaded);
            }
            else
            {
                editor.SetMessage(loaded.Error);
            }
            return;
        }

        // 命中エフェクトの選択肢。読めなくても他の項目は編集できる。
        std::string ignored;
        ParticleEffectPresets::GetEffectNames(loaded.Data.EffectNames, ignored);
        s_Bullets = std::move(loaded);
    }

    std::vector<std::string> GetNames(const auto& items)
    {
        std::vector<std::string> names;
        for (const auto& item : items)
        {
            names.push_back(item.Name);
        }
        return names;
    }
}

bool ImGui_CombatSettings::IsEnemyMeleeModified() { return s_Melee.IsModified; }
bool ImGui_CombatSettings::IsEnemyRangedModified() { return s_Ranged.IsModified; }
bool ImGui_CombatSettings::IsEnemyAnimationsModified() { return s_Animations.IsModified; }
bool ImGui_CombatSettings::IsBulletsModified() { return s_Bullets.IsModified; }

void ImGui_CombatSettings::DrawEnemyMelee(SceneEditor& editor)
{
    ImGui::PushID("EnemyMelee");
    FileAction action = DrawFileBar("File", "all melee robots", "assets/settings/enemy_robot.json", s_Melee.IsModified, true);
    if (!s_Melee.IsLoaded || action == FileAction::Reload)
    {
        Draft<EnemyRobotData> loaded;
        loaded.IsLoaded = true;
        if (EnemyRobotDataLoader::LoadCharacter("assets/settings/enemy_robot.json", loaded.Data, loaded.Error))
        {
            s_Melee = std::move(loaded);
        }
        else if (!s_Melee.IsLoaded)
        {
            s_Melee = std::move(loaded);
        }
        else
        {
            editor.SetMessage(loaded.Error);
        }
        action = FileAction::None;
    }
    if (!s_Melee.Error.empty())
    {
        ShowLoadError(s_Melee.Error);
        ImGui::PopID();
        return;
    }
    EnemyRobotData& data = s_Melee.Data;
    if (action == FileAction::Save || action == FileAction::SaveAndRestart)
    {
        std::string error;
        if (EnemyRobotDataLoader::SaveCharacter(data, error))
        {
            s_Melee.IsModified = false;
            if (action == FileAction::SaveAndRestart)
            {
                editor.RequestStageRestart();
            }
        }
        ShowResult(editor, error, "Saved melee robot settings.");
    }
    ImGui::TextWrapped("The melee robot walks toward the player. When the player is close enough it stops, charges, and discharges electricity in a sphere around itself.");
    bool isChanged = DrawBody(data);

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used whenever the player is inside the detection range.");
    isChanged |= DrawAction("Idle (waiting)", data.Actions.Idle, kTurn, "Used when the player is out of range or already at the stop distance.");
    if (ImGui::TreeNode("Not chosen by the current AI"))
    {
        ImGui::TextWrapped("The AI never starts these by itself. They only run when code requests them, so changing them has no visible effect now.");
        isChanged |= DrawAction("Run", data.Actions.Run, kAllFields, "A faster approach.");
        isChanged |= DrawAction("WalkBack", data.Actions.WalkBack, kDetection | kSpeed | kTurn, "Backs away while facing the player.");
        ImGui::TreePop();
    }

    ImGui::SeparatorText("Electric attack");
    ImGui::TextDisabled("Order: charge (warning circle grows) -> discharge (hit is active) -> recovery (cannot attack again).");
    EnemyRobotElectricAttackSettings& electric = data.ElectricAttack;
    isChanged |= Float("Trigger range", electric.TriggerRange, 0.01f, 0.01f, 1000.0f, "%.2f", "標的がこの距離に入ると充電を始める。\n歩いて止まる位置から届くよう、Walk の Stop distance より大きくする（小さいと保存できない）。");
    isChanged |= Float("Hit radius", electric.Radius, 0.01f, 0.01f, 1000.0f, "%.2f", "放電が当たる球の半径（ワールド単位）。球の中心は体の中心。\n地面の警告円も同じ半径で出る。Trigger range より大きくすると、近づいた相手が逃げにくい。");
    isChanged |= Float("Charge seconds", electric.ChargeSeconds, 0.01f, 0.01f, 60.0f, "%.2f", "充電にかける秒数。この間は動かず、地面の警告円が広がる。主役が逃げられる猶予になる。");
    isChanged |= Float("Active seconds", electric.ActiveSeconds, 0.01f, 0.01f, electric.RecoverySeconds, "%.2f", "放電の当たり判定が出ている秒数。Recovery seconds 以下にする。");
    isChanged |= Float("Recovery seconds", electric.RecoverySeconds, 0.01f, electric.ActiveSeconds, 60.0f, "%.2f", "放電してから、次に動いたり放電したりできるまでの秒数。主役が反撃できる隙になる。");
    const bool isColorChanged = ImGui::ColorEdit4("Warning color", &electric.WarningColor.x);
    ImGui::SetItemTooltip("充電中に地面へ出す警告円の色と不透明度（各 0～1）。");
    isChanged |= isColorChanged;
    constexpr const char* kCounterWarningTypes[] = {"Just evade", "Just parry"};
    int counterWarningType = static_cast<int>(electric.CounterWarning.Type);
    if (ImGui::Combo("Counter warning", &counterWarningType, kCounterWarningTypes, 2))
    {
        electric.CounterWarning.Type = static_cast<CounterWarningType>(counterWarningType);
        isChanged = true;
    }
    ImGui::SetItemTooltip("命中直前の十字の予告で勧める対処。精密回避と弾きで十字の色が変わる（色は game_ui.json）。");
    isChanged |= Float("Counter warning seconds", electric.CounterWarning.Seconds, 0.01f, 0.01f, 5.0f, "%.2f", "命中の何秒前から十字の予告と警告音を出すか。");
    ImGui::TextDisabled("What a hit does to the player:");
    ImGui::PushID("ElectricAttack");
    isChanged |= DrawAttack(electric.Attack);
    ImGui::PopID();
    s_Melee.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyRanged(SceneEditor& editor)
{
    ImGui::PushID("EnemyRanged");
    FileAction action = DrawFileBar("File", "all ranged robots", "assets/settings/enemy_robot_ranged.json", s_Ranged.IsModified, true);
    if (!s_Ranged.IsLoaded || action == FileAction::Reload)
    {
        Draft<RangedData> loaded;
        loaded.IsLoaded = true;
        if (EnemyRobotDataLoader::LoadRangedCharacter(loaded.Data.Character, loaded.Data.Shooting, loaded.Error))
        {
            s_Ranged = std::move(loaded);
        }
        else if (!s_Ranged.IsLoaded)
        {
            s_Ranged = std::move(loaded);
        }
        else
        {
            editor.SetMessage(loaded.Error);
        }
        action = FileAction::None;
    }
    if (!s_Ranged.Error.empty())
    {
        ShowLoadError(s_Ranged.Error);
        ImGui::PopID();
        return;
    }
    EnemyRobotData& data = s_Ranged.Data.Character;
    EnemyRobotShootingSettings& shooting = s_Ranged.Data.Shooting;
    if (action == FileAction::Save || action == FileAction::SaveAndRestart)
    {
        std::string error;
        if (EnemyRobotDataLoader::SaveRangedCharacter(data, shooting, error))
        {
            s_Ranged.IsModified = false;
            if (action == FileAction::SaveAndRestart)
            {
                editor.RequestStageRestart();
            }
        }
        ShowResult(editor, error, "Saved ranged robot settings.");
    }
    ImGui::TextWrapped("The ranged robot keeps its distance and shoots. Too far: it walks closer. Too close: it backs away. In between: it stands, aims, and fires one bullet pattern, then waits for the cooldown.");
    bool isChanged = DrawBody(data);

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used when the player is farther than the attack range. Its detection range is also how far the robot notices the player at all.");
    isChanged |= DrawAction("WalkBack (retreat)", data.Actions.WalkBack, kSpeed | kTurn, "Used when the player is closer than the retreat distance.");
    isChanged |= DrawAction("Idle (aiming)", data.Actions.Idle, kTurn, "Used inside the attack range while waiting to shoot.");
    isChanged |= DrawAction("Shoot", data.Actions.Shoot, kTurn, "Used during the shooting animation. A slower turn makes the shots easier to sidestep.");
    if (ImGui::TreeNode("Not chosen by the current AI"))
    {
        ImGui::TextWrapped("The AI never starts this by itself, so changing it has no visible effect now.");
        isChanged |= DrawAction("Run", data.Actions.Run, kAllFields, "A faster approach.");
        ImGui::TreePop();
    }

    ImGui::SeparatorText("Shooting");
    isChanged |= Float("Attack range", shooting.AttackRange, 0.05f, shooting.RetreatDistance + 0.01f, 1000.0f, "%.2f", "標的がこの距離以内なら立ち止まって撃つ。これより遠いと歩いて近づく。\nWalk の Stop distance より大きくする（小さいと保存できない）。");
    isChanged |= Float("Retreat distance", shooting.RetreatDistance, 0.05f, 0.0f, shooting.AttackRange - 0.01f, "%.2f", "標的がこの距離より近いと後ろへ下がる。Attack range より小さくする。0 なら下がらない。");
    isChanged |= Float("Cooldown seconds", shooting.CooldownSeconds, 0.05f, 0.0f, 600.0f, "%.2f", "パターンを撃ち終えるか中断されてから、次のパターンを始められるまでの秒数。攻撃の頻度を決める。");
    isChanged |= Degrees("Aim tolerance (deg)", shooting.AimTolerance, 0.25f, 0.0f, 180.0f, "体の正面と標的の方向の差がこの角度以内になったら撃ち始める。小さいほど正確に向いてから撃つ。");
    const bool isMuzzleChanged = ImGui::DragFloat3("Muzzle offset", &shooting.MuzzleOffset.x, 0.01f);
    ImGui::SetItemTooltip("弾が出る位置。ロボットの足元を原点にしたローカル座標で、x は右、y は上、前方は -z。");
    isChanged |= isMuzzleChanged;
    if (!s_Bullets.IsLoaded)
    {
        LoadBullets(editor);
    }
    isChanged |= SelectName("Bullet pattern", shooting.Pattern, GetNames(s_Bullets.Data.Patterns), nullptr, "一回の攻撃で撃つ弾の並び。内容は Bullets の頁で編集する。");
    if (ImGui::Button("Edit bullet patterns and styles"))
    {
        editor.Select(EditorSelection::Kind::Bullets);
    }
    ImGui::TextDisabled("What one bullet does to the player:");
    ImGui::PushID("ShootingAttack");
    isChanged |= DrawAttack(shooting.Attack);
    ImGui::PopID();
    s_Ranged.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyAnimations(SceneEditor& editor)
{
    ImGui::PushID("EnemyAnimations");
    FileAction action = DrawFileBar("File", "both robots", "assets/settings/enemy_robot_animations.json", s_Animations.IsModified, true);
    if (!s_Animations.IsLoaded || action == FileAction::Reload)
    {
        Draft<EnemyRobotAnimationDefinitionSet> loaded;
        loaded.IsLoaded = true;
        if (EnemyRobotDataLoader::LoadAnimations(loaded.Data, loaded.Error))
        {
            s_Animations = std::move(loaded);
        }
        else if (!s_Animations.IsLoaded)
        {
            s_Animations = std::move(loaded);
        }
        else
        {
            editor.SetMessage(loaded.Error);
        }
        action = FileAction::None;
    }
    if (!s_Animations.Error.empty())
    {
        ShowLoadError(s_Animations.Error);
        ImGui::PopID();
        return;
    }
    if (action == FileAction::Save || action == FileAction::SaveAndRestart)
    {
        std::string error;
        if (EnemyRobotDataLoader::SaveAnimations(s_Animations.Data, error))
        {
            s_Animations.IsModified = false;
            if (action == FileAction::SaveAndRestart)
            {
                editor.RequestStageRestart();
            }
        }
        ShowResult(editor, error, "Saved enemy animations.");
    }
    ImGui::TextWrapped("Which animation clip each robot state plays, and when in the clip its events fire. ElectricDischarge is for the melee robot.");
    struct Row
    {
        const char* Name;
        EnemyRobotAnimationDefinition EnemyRobotAnimationDefinitionSet::* Member;
        const char* Description;
    };
    constexpr Row rows[] =
    {
        {"Idle", &EnemyRobotAnimationDefinitionSet::Idle, "Standing. Also shown while the melee robot charges."},
        {"Walk", &EnemyRobotAnimationDefinitionSet::Walk, "Approaching the player."},
        {"WalkBack", &EnemyRobotAnimationDefinitionSet::WalkBack, "Backing away (ranged robot)."},
        {"Run", &EnemyRobotAnimationDefinitionSet::Run, "Not chosen by the current AI."},
        {"Shoot", &EnemyRobotAnimationDefinitionSet::Shoot, "One play fires one wave of the bullet pattern."},
        {"ElectricDischarge", &EnemyRobotAnimationDefinitionSet::ElectricDischarge, "One upper-body turn when the melee robot discharges."},
        {"Damage", &EnemyRobotAnimationDefinitionSet::Damage, "Played when hit. The robot cannot act until it ends."},
        {"Death", &EnemyRobotAnimationDefinitionSet::Death, "Played at zero health. The robot is removed when it ends."},
    };
    bool isChanged = false;
    for (const Row& row : rows)
    {
        if (!ImGui::TreeNode(row.Name)) continue;

        EnemyRobotAnimationDefinition& animation = s_Animations.Data.*row.Member;
        ImGui::TextDisabled("%s", row.Description);
        isChanged |= Text("Animation file", animation.AnimationFile, "再生するクリップのファイル名。\nassets/model/samgrady_mech_low_poly/converted/ からの相対。");
        if (row.Member != &EnemyRobotAnimationDefinitionSet::ElectricDischarge)
        {
            isChanged |= ImGui::Checkbox("Loop", &animation.IsLooping);
            ImGui::SetItemTooltip("終わりまで再生したら先頭へ戻って繰り返す。歩きや待機は ON、一回で終わる動作は OFF。");
        }
        isChanged |= Float("Playback speed", animation.PlaybackSpeed, 0.01f, 0.01f, 10.0f, "%.2f", "再生の倍率。1 が元の速さ。\n一回で終わる動作では、小さいほど動作が長くなり、イベントも遅く起きる。");
        isChanged |= Float("Blend seconds", animation.BlendSeconds, 0.005f, 0.0f, 5.0f, "%.3f", "前の動作からこの動作へ姿勢を混ぜて切り替える秒数。0 は即時に切り替わる。");
        for (std::size_t index = 0; index < animation.Events.size(); ++index)
        {
            AnimationEventMarker& event = animation.Events[index];
            ImGui::PushID(static_cast<int>(index));
            float ratio = static_cast<float>(event.ClipRatio);
            const std::string label = "Event: " + event.Name + " (clip ratio)";
            if (ImGui::SliderFloat(label.c_str(), &ratio, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
            {
                event.ClipRatio = ratio;
                isChanged = true;
            }
            const char* tip = "クリップのどの位置でこの通知を出すか。0 が先頭、1 が末尾。";
            if (event.Name == "Shoot")
            {
                tip = "弾を撃つ瞬間。クリップの 0（先頭）～1（末尾）の位置。銃を構え終わる位置に合わせる。";
            }
            else if (event.Name == "ShootEnd")
            {
                tip = "射撃動作が終わり、次の行動（次の波か移動）へ移れる瞬間。1 より小さくすると動作の終わりを切り上げる。";
            }
            else if (event.Name == "DamageEnd")
            {
                tip = "被弾の硬直が終わる瞬間。小さくすると早く立ち直る。";
            }
            else if (event.Name == "DeathRemove")
            {
                tip = "倒れたロボットを消す瞬間。";
            }
            ImGui::SetItemTooltip("%s", tip);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    s_Animations.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawBullets(SceneEditor& editor)
{
    ImGui::PushID("Bullets");
    FileAction action = DrawFileBar("File", "all enemy bullets", "assets/settings/bullet_patterns.json + bullet_styles.json", s_Bullets.IsModified, false);
    if (!s_Bullets.IsLoaded || action == FileAction::Reload)
    {
        LoadBullets(editor);
        action = FileAction::None;
    }
    if (!s_Bullets.Error.empty())
    {
        ShowLoadError(s_Bullets.Error);
        ImGui::PopID();
        return;
    }
    BulletData& data = s_Bullets.Data;
    if (action == FileAction::Save)
    {
        std::string error;
        const bool isPatternsSaved = BulletPatternLoader::SaveAll(data.Patterns, error);
        const bool isStylesSaved = isPatternsSaved && BulletStyleLoader::Save(data.Styles, error);
        if (isPatternsSaved && !isStylesSaved)
        {
            error = "Patterns were saved, but styles were not: " + error;
        }
        if (isStylesSaved)
        {
            s_Bullets.IsModified = false;
            // 外見は BulletManager が起動時に読む。読み直して、飛んでいる弾にもすぐ反映する。
            if (const std::shared_ptr<BulletManager> bullets = BulletManager::GetInstance())
            {
                bullets->Initialize(error);
            }
        }
        ShowResult(editor, error, "Saved bullets. Styles apply now; patterns apply when the stage restarts.");
    }
    ImGui::TextWrapped("A pattern is how bullets are fired (how many, how wide, how fast). A style is how one bullet looks. A pattern picks one style; the ranged robot picks one pattern.");
    ImGui::TextDisabled("Save applies styles at once. Patterns are read when a robot spawns:");
    ImGui::SameLine();
    if (ImGui::SmallButton("Restart stage"))
    {
        editor.RequestStageRestart();
    }
    bool isChanged = false;

    ImGui::SeparatorText("Patterns");
    static int s_Pattern = 0;
    static int s_Style = 0;
    s_Pattern = std::clamp(s_Pattern, 0, static_cast<int>(data.Patterns.size()) - 1);
    s_Style = std::clamp(s_Style, 0, static_cast<int>(data.Styles.size()) - 1);
    if (!data.Patterns.empty())
    {
        ImGui::PushID("Pattern");
        if (ImGui::BeginCombo("Pattern", data.Patterns[static_cast<std::size_t>(s_Pattern)].Name.c_str()))
        {
            for (int index = 0; index < static_cast<int>(data.Patterns.size()); ++index)
            {
                if (ImGui::Selectable(data.Patterns[static_cast<std::size_t>(index)].Name.c_str(), index == s_Pattern))
                {
                    s_Pattern = index;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("編集するパターン。どの敵が使うかは、遠距離ロボットの頁の Bullet pattern で選ぶ。");
        BulletPatternSettings& pattern = data.Patterns[static_cast<std::size_t>(s_Pattern)];
        isChanged |= Int("Bullets per wave", pattern.Count, 1, 512, "一波（射撃動作一回）で同時に撃つ弾の数。");
        isChanged |= Float("Spread (deg)", pattern.SpreadDegrees, 0.5f, 0.0f, 180.0f, "%.1f", "一波の弾を並べる水平の角度幅。射手の正面を中心に、等間隔で左右へ広げる。\n0 なら全弾が同じ方向へ飛ぶ。弾数が 1 の時は使わない。");
        isChanged |= Int("Waves", pattern.Waves, 1, 64, "一回の攻撃で繰り返す射撃動作の回数。\n一波ごとに射撃アニメーションを一回再生する。途中で被弾すると残りの波は撃たない。");
        int aim = static_cast<int>(pattern.Aim);
        const bool isAimChanged = ImGui::Combo("Aim", &aim, "Each wave\0Keep first wave direction\0");
        ImGui::SetItemTooltip("二波目以降の向き。\nEach wave: 毎波、標的へ向き直してから撃つ（追いかける弾幕）。\nKeep first wave direction: 一波目の向きを最後まで使う（動けば避けられる弾幕）。");
        if (isAimChanged)
        {
            pattern.Aim = static_cast<BulletPatternAim>(aim);
            isChanged = true;
        }
        isChanged |= Float("Bullet speed", pattern.ProjectileSpeed, 0.05f, 0.01f, 200.0f, "%.2f", "弾の速さ（ワールド単位/秒）。弾は水平にまっすぐ飛ぶ。");
        isChanged |= Float("Bullet lifetime (sec)", pattern.ProjectileLifetimeSeconds, 0.05f, 0.01f, 600.0f, "%.2f", "撃ってから消えるまでの秒数。速さ × 秒数が届く距離になる。");
        ImGui::TextDisabled("Reach: %.1f world units", pattern.ProjectileSpeed * pattern.ProjectileLifetimeSeconds);
        isChanged |= Float("Bullet radius", pattern.ProjectileRadius, 0.005f, 0.005f, 50.0f, "%.3f", "弾の半径（ワールド単位）。見た目の大きさと当たり判定の両方に使う。");
        isChanged |= SelectName("Bullet style", pattern.ProjectileStyle, GetNames(data.Styles), nullptr, "この弾の外見。下の Styles で編集する。");
        isChanged |= Float("Style intensity", pattern.ProjectileIntensity, 0.01f, 0.0f, 100.0f, "%.2f", "外見の色に掛ける倍率。1 が Styles の色そのまま。大きくすると Bloom で強く光る。");
        ImGui::PopID();
    }

    ImGui::SeparatorText("Styles");
    if (!data.Styles.empty())
    {
        ImGui::PushID("Style");
        if (ImGui::BeginCombo("Style", data.Styles[static_cast<std::size_t>(s_Style)].Name.c_str()))
        {
            for (int index = 0; index < static_cast<int>(data.Styles.size()); ++index)
            {
                if (ImGui::Selectable(data.Styles[static_cast<std::size_t>(index)].Name.c_str(), index == s_Style))
                {
                    s_Style = index;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("編集する外見。弾は球で、中心の色・輪郭の光・内部の模様・高光を重ねて描く。");
        BulletStyleSettings& style = data.Styles[static_cast<std::size_t>(s_Style)];
        int blend = static_cast<int>(style.BlendMode);
        const bool isBlendChanged = ImGui::Combo("Blend mode", &blend, "Opaque\0Additive\0Alpha\0");
        ImGui::SetItemTooltip("背景との重ね方。\nOpaque: 不透明。後ろが見えない、はっきりした弾。\nAdditive: 加算。背景に光を足す、光の玉のような弾。\nAlpha: 半透明。後ろが透けて見える弾。");
        if (isBlendChanged)
        {
            style.BlendMode = static_cast<BulletBlendMode>(blend);
            isChanged = true;
        }
        ImGui::BeginDisabled(style.BlendMode == BulletBlendMode::Opaque);
        isChanged |= Float("Opacity", style.Opacity, 0.01f, 0.0f, 1.0f, "%.2f", "中心の不透明度（Additive では明るさの割合）。輪郭は常に濃く残る。Opaque では使わない。");
        ImGui::EndDisabled();
        isChanged |= HdrColor("Core color", style.CoreColor, "カメラへ向いている中心部分の色（リニア RGB）。1 を超える値は Bloom で光る。");
        isChanged |= HdrColor("Rim color", style.RimColor, "球の輪郭に出る発光の色。中心より明るくすると、縁が光る弾になる。");
        isChanged |= Float("Rim power", style.RimPower, 0.05f, 0.05f, 64.0f, "%.2f", "輪郭の光の細さ。大きいほど縁だけが細く光り、小さいほど中心まで広がる。");
        isChanged |= HdrColor("Noise color", style.NoiseColor, "内部を流れる模様の色。黒（0, 0, 0）なら模様を描かない。");
        isChanged |= Float("Noise scale", style.NoiseScale, 0.05f, 0.05f, 100.0f, "%.2f", "模様の細かさ。大きいほど細かい。");
        isChanged |= Float("Noise speed", style.NoiseSpeed, 0.01f, -20.0f, 20.0f, "%.2f", "模様が流れる速さ（1/秒）。0 で止まる。");
        isChanged |= Float("Noise contrast", style.NoiseContrast, 0.05f, 0.05f, 32.0f, "%.2f", "大きいほど模様の明るい部分が細く、暗い部分が広くなる。");
        isChanged |= HdrColor("Highlight color", style.HighlightColor, "擬似光源が当たって見える高光（つや）の色。黒なら描かない。");
        isChanged |= Float("Highlight power", style.HighlightPower, 0.5f, 0.5f, 512.0f, "%.1f", "高光の鋭さ。大きいほど小さく鋭い点になる。");
        const bool isDirectionChanged = ImGui::DragFloat3("Highlight direction", &style.HighlightDirection.x, 0.01f);
        ImGui::SetItemTooltip("擬似光源の方向。x は画面の右、y は上、z はカメラ側。場面の光源とは無関係。0, 0, 0 にはできない。");
        isChanged |= isDirectionChanged;
        isChanged |= Float("Shading", style.Shading, 0.01f, 0.0f, 1.0f, "%.2f", "擬似光源の陰影を中心色と模様へ掛ける割合。0 で陰影なし（平らに見える）、1 で裏側が真っ暗（立体的）。");
        isChanged |= SelectName("Hit effect", style.HitEffect, data.EffectNames, "(none)", "キャラクターや地形に当たった時に出す粒子。particles.json のエフェクト名。");
        ImGui::PopID();
    }
    s_Bullets.IsModified |= isChanged;
    ImGui::PopID();
}
