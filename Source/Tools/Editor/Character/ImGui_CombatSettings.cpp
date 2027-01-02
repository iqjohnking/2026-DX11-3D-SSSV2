#include "Tools/Editor/Character/ImGui_CombatSettings.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Core/Game.h"
#include "Tools/Editor/Character/ImGui_CharacterEvents.h"

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"
#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
#include "Object/Bullet/BulletLibrary.h"
#include "Object/Bullet/Definition/BulletPatternLoader.h"
#include "Graphics/Bullets/BulletStyleLoader.h"

#include "Tools/Editor/ImGui_GameSettings.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/Editor/SettingNameReferences.h"
#include "Tools/ImGui_NamedList.h"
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
    FileAction DrawFileBar(const char* id, const char* affects, const char* path, bool isModified, bool isRestartNeeded)
    {
        const char* effect = isRestartNeeded ? ImGui_SettingsBar::kOnRestart : "Styles when saved; patterns when the stage restarts.";
        const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw(id, affects, path, effect, isModified);
        if (action == ImGui_SettingsBar::Action::Save) return FileAction::Save;

        if (action == ImGui_SettingsBar::Action::Reload) return FileAction::Reload;

        if (!isRestartNeeded) return FileAction::None;

        ImGui::PushID(id);
        const bool isRestart = ImGui::Button("Save and restart stage");
        ImGui::SetItemTooltip("敵は生成される時にだけこの設定ファイルを読む。\n保存してから場面を作り直し、今の関卡ですぐ確かめる。\n主役は開始位置へ戻り、倒した敵も元に戻る。");
        ImGui::PopID();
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
        ImGui::SetItemTooltip("衝撃力。受けた側の重さ（Weight）と比べて、被弾の状態が決まる。\n重さより弱い: 閃光とダメージだけ。\n重さ以上: 行動を中断させる。\n"
            "Heavy が Heavy より軽い相手に当たった時だけ、撃ち飛ばす。\nNone はどの重さにも反応を起こさない。カメラの揺れも衝撃力で決まる。");
        if (isStrengthChanged)
        {
            attack.Strength = static_cast<HitStrength>(strength);
            isChanged = true;
        }
        ImGui::BeginDisabled(attack.Strength == HitStrength::None);
        isChanged |= Float("Knockback speed", attack.KnockbackSpeed, 0.05f, 0.0f, 100.0f, "%.2f", "押し出す水平方向の初速（ワールド単位/秒）。0 なら動かず、モデルだけが揺れる。");
        isChanged |= Float("Knockback seconds", attack.KnockbackSeconds, 0.01f, 0.0f, 10.0f, "%.2f", "押し出しが続く秒数。この間、受けた側は次の行動へ移れない。");
        ImGui::BeginDisabled(attack.Strength != HitStrength::Heavy);
        isChanged |= Float("Launch speed", attack.LaunchSpeed, 0.05f, 0.0f, 100.0f, "%.2f", "撃ち飛ばした時の上向きの初速。0 なら水平にだけ飛ぶ。Heavy だけが使う。");
        ImGui::EndDisabled();
        isChanged |= Float("Shake distance", attack.ShakeDistance, 0.005f, 0.0f, 10.0f, "%.3f", "モデルが揺れる幅（ワールド単位）。位置は動かず、見た目だけ揺れる。Knockback speed が 0 の攻撃だけが使う。");
        isChanged |= Float("Shake seconds", attack.ShakeSeconds, 0.01f, 0.0f, 10.0f, "%.2f", "モデルが揺れる秒数。Knockback speed が 0 の攻撃だけが使う。");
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
        int weight = static_cast<int>(data.Movement.Weight);
        if (ImGui::Combo("Weight", &weight, "None\0Light\0Medium\0Heavy\0SuperHeavy\0"))
        {
            data.Movement.Weight = static_cast<CharacterWeight>(weight);
            isChanged = true;
        }
        ImGui::SetItemTooltip("体の重さ。\n被弾: 攻撃の Hit strength が重さ以上なら行動を中断し、Heavy の攻撃は Heavy より軽い相手を撃ち飛ばす。SuperHeavy は反応しない。\n"
            "押し合い: 体が重なった時は軽い方だけが退き、同じ重さなら半分ずつ退く。");
        ImGui::SeparatorText("Chase & return home");
        isChanged |= Float("Chase seconds", data.ChaseSeconds, 0.01f, 0.0f, 60.0f, "%.2f", "見失った後も追跡を続ける秒数。");
        isChanged |= Float("Return stuck seconds", data.ReturnStuckSeconds, 0.01f, 0.01f, 60.0f, "%.2f", "帰還中に近づけないまま、この秒数が過ぎるとその場で止まる。");
        isChanged |= Float("Return arrival distance", data.ReturnArrivalDistance, 0.01f, 0.0f, 100.0f, "%.2f", "元の場所に着いたと見なす水平距離。移動を止めて元の向きに戻る。");
        isChanged |= Float("Return progress distance", data.ReturnProgressDistance, 0.01f, 0.01f, 100.0f, "%.2f", "帰還先へこの距離だけ近づくたびに、進めない時間を数え直す。");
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
            isChanged |= Float("Detection range", action.DetectionRange, 0.1f, 0.0f, 1000.0f, "%.1f", "標的（主役）に自分で気付く水平距離。\n感嘆符を出す敵は、近くの仲間から知らされると、これより遠い位置へも向かう。");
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
        ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "Cannot read the settings file. Fix it, then press Reload.");
        ImGui::TextWrapped("%s", error.c_str());
    }

    // 初回の読み込みは失敗しても編集稿に入れ、頁にエラーを出す。再読込の失敗は今の編集稿を残し、知らせるだけ。
    template <typename T, typename LoadFunction>
    void LoadDraft(SceneEditor& editor, Draft<T>& draft, LoadFunction load)
    {
        Draft<T> loaded;
        loaded.IsLoaded = true;
        if (load(loaded.Data, loaded.Error) || !draft.IsLoaded)
        {
            draft = std::move(loaded);
        }
        else
        {
            editor.SetMessage(loaded.Error);
        }
    }

    // 保存できたら未保存の印を消し、SaveAndRestart なら場面を作り直す。
    template <typename T, typename SaveFunction>
    void SaveDraft(SceneEditor& editor, Draft<T>& draft, FileAction action, SaveFunction save, const char* success)
    {
        if (action != FileAction::Save && action != FileAction::SaveAndRestart) return;

        std::string error;
        if (save(error))
        {
            draft.IsModified = false;
            if (action == FileAction::SaveAndRestart)
            {
                editor.RequestStageRestart();
            }
        }
        ShowResult(editor, error, success);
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

    // ===== 浮遊ロボット =====
    Draft<RangedData> s_Flying;

    // ===== 王 =====
    struct BossData
    {
        EnemyRobotData Character;
        EnemyRobotShootingSettings Shooting;
        EnemyRobotBossSettings Boss;
    };
    Draft<BossData> s_Boss;

    // ===== 敵のアニメーション =====
    Draft<EnemyRobotAnimationDefinitionSet> s_Animations;

    // ===== 弾 =====
    struct BulletData
    {
        std::map<std::string, BulletPatternSettings> Patterns;
        std::map<std::string, BulletStyleSettings> Styles;
        // 追加する項目の初期値。
        BulletPatternSettings NewPattern;
        BulletStyleSettings NewStyle;
    };
    Draft<BulletData> s_Bullets;
    std::string s_SelectedPattern;
    std::string s_SelectedStyle;
    ImGui_NamedList::State s_PatternList;
    ImGui_NamedList::State s_StyleList;
    // ほかのファイルの参照は保存時にまとめて書き換える。
    NamedList::PendingRenames s_PatternRenames;
    NamedList::PendingRenames s_StyleRenames;
    // 敵の頁で選べるパターン。弾を保存する前に敵を保存しても参照先が欠けないよう、ファイルにある名前だけにする。
    std::vector<std::string> s_SavedPatternNames;

    constexpr std::array<std::string_view, 1> kPatternKeys = {"pattern"};
    constexpr std::array<std::string_view, 1> kStyleKeys = {"bulletStyle"};
    constexpr SettingNameReferences::Format kPatternReferences = {kPatternKeys, {}, "bullet_patterns.json"};
    constexpr SettingNameReferences::Format kStyleReferences = {kStyleKeys, {}, "bullet_styles.json"};

    std::vector<std::string> GetNames(const auto& items)
    {
        std::vector<std::string> names;
        for (const auto& [name, item] : items)
        {
            names.push_back(name);
        }
        return names;
    }

    // 読み込みと保存の後に、ファイルにある名前で始め直す。
    void ResetBulletNames(const BulletData& data)
    {
        s_PatternRenames.Reset(data.Patterns);
        s_StyleRenames.Reset(data.Styles);
        s_SavedPatternNames = GetNames(data.Patterns);
    }

    void LoadBullets(SceneEditor& editor)
    {
        LoadDraft(editor, s_Bullets, [](BulletData& data, std::string& error)
        {
            // 命中エフェクトの選択肢も新しくする。読めなくても他の項目は編集できる。
            ImGui_CharacterEvents::LoadEventResourceNames(ImGui_CharacterEvents::GetEventResourceNames());
            if (!BulletPatternLoader::LoadAll(data.Patterns, data.NewPattern, error) || !BulletStyleLoader::LoadAll(data.Styles, data.NewStyle, error)) return false;

            ResetBulletNames(data);
            return true;
        });
    }

    // 敵の編集稿にある、使うパターンの名前。
    struct PatternUser
    {
        const char* Label;
        bool& IsLoaded;
        std::string& Pattern;
    };
    std::array<PatternUser, 3> GetPatternUsers()
    {
        return {{
            {"Unsaved ranged robot", s_Ranged.IsLoaded, s_Ranged.Data.Shooting.Pattern},
            {"Unsaved flying robot", s_Flying.IsLoaded, s_Flying.Data.Shooting.Pattern},
            {"Unsaved boss", s_Boss.IsLoaded, s_Boss.Data.Shooting.Pattern},
        }};
    }

    // 設定ファイルと、未保存の敵の編集稿の両方から探す。
    std::vector<std::string> FindPatternUsers(const std::string& savedName)
    {
        std::vector<std::string> users = SettingNameReferences::FindFileReferences(kPatternReferences, savedName);
        if (!users.empty()) return users;

        for (const PatternUser& user : GetPatternUsers())
        {
            if (user.IsLoaded && user.Pattern == savedName)
            {
                users.push_back(user.Label);
            }
        }
        return users;
    }

    // パターンは同じ編集稿にあるので、ファイルではなく編集稿の今の値で調べる。
    std::vector<std::string> FindStyleUsers(const std::string& name)
    {
        std::vector<std::string> users = SettingNameReferences::FindFileReferences(kStyleReferences, s_StyleRenames.GetSavedName(name));
        std::erase_if(users, [](const std::string& user) { return user.starts_with(BulletPatternLoader::kPath); });
        for (const auto& [patternName, pattern] : s_Bullets.Data.Patterns)
        {
            if (pattern.BulletStyle == name)
            {
                users.push_back("Pattern " + patternName);
            }
        }
        return users;
    }

    // 同じ編集稿にあるパターンは、その場で参照を合わせる。
    void ApplyStyleChange(BulletData& data, const NamedList::Change& change)
    {
        if (change.Type == NamedList::Action::Rename)
        {
            for (auto& [name, pattern] : data.Patterns)
            {
                if (pattern.BulletStyle == change.Name)
                {
                    pattern.BulletStyle = change.NewName;
                }
            }
            if (data.NewPattern.BulletStyle == change.Name)
            {
                data.NewPattern.BulletStyle = change.NewName;
            }
        }
        // 初期値の外見が消えたら、残っている外見で始める。
        if (!data.Styles.empty() && !data.Styles.contains(data.NewPattern.BulletStyle))
        {
            data.NewPattern.BulletStyle = data.Styles.begin()->first;
        }
    }

    // ----- 型をまたいで同じ並びの区画 -----
    // 遠距離・浮遊・王の射撃。弾の並びは Bullets の頁で編集する。
    bool DrawShooting(SceneEditor& editor, EnemyRobotShootingSettings& shooting, bool isRetreatUsed = true)
    {
        ImGui::SeparatorText("Shooting");
        bool isChanged = Float("Attack range", shooting.AttackRange, 0.05f, shooting.RetreatDistance + 0.01f, 1000.0f, "%.2f", "標的がこの距離以内なら立ち止まって撃つ。これより遠いと歩いて近づく。\nWalk の Stop distance より大きくする（小さいと保存できない）。");
        if (isRetreatUsed)
        {
            isChanged |= Float("Retreat distance", shooting.RetreatDistance, 0.05f, 0.0f, shooting.AttackRange - 0.01f, "%.2f", "標的がこの距離より近いと後ろへ下がる。Attack range より小さくする。0 なら下がらない。");
        }
        else if (ImGui::TreeNode("Not used by the current AI"))
        {
            ImGui::TextWrapped("The boss AI does not retreat, so Retreat distance does not affect its behavior. The shared file format still requires it to be smaller than Attack range.");
            isChanged |= Float("Retreat distance", shooting.RetreatDistance, 0.05f, 0.0f, shooting.AttackRange - 0.01f, "%.2f", "王の AI はこの値を使わない。共通のファイル形式では、0 以上かつ Attack range 未満にする必要がある。");
            ImGui::TreePop();
        }
        isChanged |= Float("Cooldown seconds", shooting.CooldownSeconds, 0.05f, 0.0f, 600.0f, "%.2f", "パターンを撃ち終えるか中断されてから、次のパターンを始められるまでの秒数。攻撃の頻度を決める。");
        isChanged |= Degrees("Aim tolerance (deg)", shooting.AimTolerance, 0.25f, 0.0f, 180.0f, "体の正面と標的の方向の差がこの角度以内になったら撃ち始める。小さいほど正確に向いてから撃つ。");
        const bool isMuzzleChanged = ImGui::DragFloat3("Muzzle offset", &shooting.MuzzleOffset.x, 0.01f);
        ImGui::SetItemTooltip("弾が出る位置。ロボットの足元を原点にしたローカル座標で、x は右、y は上、前方は -z。\n反対の腕は x を反転した位置になる（浮遊型は交互、王は両腕同時に撃つ）。");
        isChanged |= isMuzzleChanged;
        if (!s_Bullets.IsLoaded)
        {
            LoadBullets(editor);
        }
        isChanged |= SelectName("Bullet pattern", shooting.Pattern, s_SavedPatternNames, nullptr, "一回の攻撃で撃つ弾の並び。内容は Bullets の頁で編集する。追加したパターンは Bullets を保存すると選べる。");
        if (ImGui::Button("Edit bullet patterns and styles"))
        {
            ImGui_GameSettings::Open(ImGui_GameSettings::Page::Bullets);
        }
        ImGui::TextDisabled("What one bullet does to the player:");
        ImGui::PushID("ShootingAttack");
        isChanged |= DrawAttack(shooting.Attack);
        ImGui::PopID();
        return isChanged;
    }

    // 命中直前の十字の攻撃予告。
    bool DrawAttackWarning(AttackWarningSettings& warning)
    {
        constexpr const char* kAttackWarningTypes[] = {"Just evade", "Just parry"};
        bool isChanged = false;
        int type = static_cast<int>(warning.Type);
        if (ImGui::Combo("Attack warning", &type, kAttackWarningTypes, 2))
        {
            warning.Type = static_cast<AttackWarningType>(type);
            isChanged = true;
        }
        ImGui::SetItemTooltip("命中直前の十字の攻撃予告で勧める対処。ジャスト回避とジャストパリィで十字の色が変わる（色は game_ui.json）。");
        isChanged |= Float("Attack warning seconds", warning.Seconds, 0.01f, 0.01f, 5.0f, "%.2f", "命中の何秒前から十字の攻撃予告と予告音を出すか。");
        return isChanged;
    }

    // 近戦と王の放電。
    bool DrawElectricAttack(EnemyRobotElectricAttackSettings& electric)
    {
        ImGui::SeparatorText("Electric attack");
        ImGui::TextDisabled("Order: charge (inner warning circle grows) -> discharge (hit is active) -> recovery (cannot attack again).");
        bool isChanged = Float("Trigger range", electric.TriggerRange, 0.01f, 0.01f, 1000.0f, "%.2f", "標的がこの距離に入ると充電を始める。\n歩いて止まる位置から届くよう、Walk の Stop distance より大きくする（小さいと保存できない）。");
        isChanged |= Float("Hit radius", electric.Radius, 0.01f, 0.01f, 1000.0f, "%.2f", "放電が当たる球の半径（ワールド単位）。球の中心は体の中心。\n地面の攻撃予告の円も同じ半径で出る。Trigger range より大きくすると、近づいた相手が逃げにくい。");
        isChanged |= Float("Charge seconds", electric.ChargeSeconds, 0.01f, 0.01f, 60.0f, "%.2f", "充電にかける秒数。この間は動かず、地面の攻撃予告の内側の円が広がる。主役が逃げられる猶予になる。");
        isChanged |= Float("Active seconds", electric.ActiveSeconds, 0.01f, 0.01f, electric.RecoverySeconds, "%.2f", "放電の当たり判定が出ている秒数。Recovery seconds 以下にする。");
        isChanged |= Float("Recovery seconds", electric.RecoverySeconds, 0.01f, electric.ActiveSeconds, 60.0f, "%.2f", "放電してから、次に動いたり放電したりできるまでの秒数。主役が反撃できる隙になる。");
        const bool isColorChanged = ImGui::ColorEdit4("Warning color", &electric.WarningColor.x);
        ImGui::SetItemTooltip("充電中に地面へ出す攻撃予告の外側の円の色と不透明度（各 0～1）。内側の円の色は全敵人共通で ground_attack_warning.json。");
        isChanged |= isColorChanged;
        isChanged |= DrawAttackWarning(electric.AttackWarning);
        ImGui::TextDisabled("What a hit does to the player:");
        ImGui::PushID("ElectricAttack");
        isChanged |= DrawAttack(electric.Attack);
        ImGui::PopID();
        return isChanged;
    }

    // 主役にジャストパリィされた時の崩れ方。
    bool DrawParry(EnemyRobotParrySettings& parry)
    {
        ImGui::SeparatorText("When just parried");
        bool isChanged = ImGui::DragInt("Parries to break", &parry.RequiredCount, 0.05f, 1, 20, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("崩れるまでに必要なジャストパリィの回数。時間が経っても減らず、崩れると数え直す。");
        isChanged |= Float("Vulnerable seconds", parry.VulnerableSeconds, 0.05f, 0.05f, 60.0f, "%.2f", "崩れて動けない秒数。空中で防がれた時は着地してから数える。");
        return isChanged;
    }

    // 近戦の跳び蹴り。溜めの長さと当たる時刻は Enemy animations の JumpKick の通知で決める。
    bool DrawJumpKick(EnemyRobotJumpKickSettings& kick)
    {
        ImGui::SeparatorText("Jump kick");
        ImGui::TextDisabled("Used when the player is too far for the electric attack. Its timing is in Enemy animations > JumpKick.");
        bool isChanged = Float("Min range", kick.MinRange, 0.05f, 0.01f, kick.MaxRange - 0.01f, "%.2f", "標的がこれより近いと跳び蹴りを使わず、歩いて近づいて放電する。");
        isChanged |= Float("Max range", kick.MaxRange, 0.05f, kick.MinRange + 0.01f, kick.MoveDistance + kick.Radius, "%.2f", "標的がこの距離まで近づくと跳び蹴りを使う。Move distance に Kick hit radius を足した距離まで。");
        isChanged |= Float("Move distance", kick.MoveDistance, 0.05f, 0.01f, 100.0f, "%.2f", "跳んで進む距離の上限。標的の位置は跳び越さない。足場の縁を越える時は自動で短くなる。");
        isChanged |= Float("Kick hit radius", kick.Radius, 0.01f, 0.01f, 1000.0f, "%.2f", "蹴りが当たる球の半径（ワールド単位）。球の中心は体の中心で、跳んでいる体と一緒に動く。\n小さくしすぎて Max range に届かなくなると保存できない。");
        isChanged |= Float("Jump height", kick.JumpHeight, 0.01f, 0.01f, 100.0f, "%.2f", "足元が上がる高さ。高いほど空中にいる時間も長くなり、同じ距離をゆっくり進む。");
        isChanged |= Float("Kick recovery seconds", kick.RecoverySeconds, 0.01f, 0.01f, 60.0f, "%.2f", "着地してから次に動けるまでの秒数。主役が反撃できる隙になる。");
        isChanged |= Float("Kick cooldown seconds", kick.CooldownSeconds, 0.05f, 0.0f, 600.0f, "%.2f", "蹴り始めてから、次に跳び蹴りを使えるまでの秒数。この間は歩いて近づいて放電する。");
        ImGui::PushID("JumpKick");
        isChanged |= DrawAttackWarning(kick.AttackWarning);
        ImGui::TextDisabled("What a hit does to the player:");
        isChanged |= DrawAttack(kick.Attack);
        ImGui::PopID();
        return isChanged;
    }

    // ----- 保存（頁の Save と「全部保存」で共用） -----
    bool SaveMelee(std::string& error) { return EnemyRobotDataLoader::SaveCharacter(s_Melee.Data, error); }
    bool SaveRanged(std::string& error) { return EnemyRobotDataLoader::SaveRangedCharacter(s_Ranged.Data.Character, s_Ranged.Data.Shooting, error); }
    bool SaveFlying(std::string& error) { return EnemyRobotDataLoader::SaveFlyingCharacter(s_Flying.Data.Character, s_Flying.Data.Shooting, error); }
    bool SaveBoss(std::string& error)
    {
        return EnemyRobotDataLoader::SaveBossCharacter(s_Boss.Data.Character, s_Boss.Data.Shooting, s_Boss.Data.Boss, error);
    }
    bool SaveAnimations(std::string& error) { return EnemyRobotDataLoader::SaveAnimations(s_Animations.Data, error); }

    // 外見、外見の参照、パターン、パターンの参照の順に書く。
    // 途中で書けなかったときは改名を覚えたままなので、もう一度 Save で続きから行える。
    bool SaveBullets(std::string& error)
    {
        BulletData& data = s_Bullets.Data;
        for (const std::string& name : s_SavedPatternNames)
        {
            if (data.Patterns.contains(s_PatternRenames.GetCurrentName(name))) continue;

            // 消したあとに、敵の頁で選ばれていないか確認する。
            const std::vector<std::string> users = FindPatternUsers(name);
            if (users.empty()) continue;

            error = "Not saved. Deleted pattern \"" + name + "\" is still used by " + users.front() + ".";
            return false;
        }
        if (!BulletStyleLoader::SaveAll(data.Styles, error)) return false;

        std::vector<std::string> changedFiles;
        if (!SettingNameReferences::RenameInFiles(kStyleReferences, s_StyleRenames.GetNames(), changedFiles, error) ||
            !BulletPatternLoader::SaveAll(data.Patterns, error) ||
            !SettingNameReferences::RenameInFiles(kPatternReferences, s_PatternRenames.GetNames(), changedFiles, error))
        {
            error = "Only part of the bullet settings is saved. Save again. " + error;
            return false;
        }

        // 読み込み済みの値も新しい名前へ移し、後の保存で旧名へ戻らないようにする。
        for (const PatternUser& user : GetPatternUsers())
        {
            user.Pattern = s_PatternRenames.GetCurrentName(user.Pattern);
        }
        BulletLibrary& library = Game::GetInstance()->GetBulletLibrary();
        library.RenameStyles([](std::string& name) { name = s_StyleRenames.GetCurrentName(name); });
        ResetBulletNames(data);
        s_Bullets.IsModified = false;
        // 外見は BulletLibrary が起動時に読む。読み直して、飛んでいる弾にもすぐ反映する。
        return library.Initialize(error);
    }

    template <typename T>
    ImGui_GameSettings::UnsavedItem MakeUnsaved(const char* label, Draft<T>& draft, bool (*save)(std::string&))
    {
        return {label, [&draft, save](std::string& error)
        {
            if (!save(error)) return false;
            draft.IsModified = false;
            return true;
        }};
    }
}

void ImGui_CombatSettings::DrawEnemyMelee(SceneEditor& editor)
{
    ImGui::PushID("EnemyMelee");
    FileAction action = DrawFileBar("File", "All melee robots", "assets/settings/enemy_robot.json", s_Melee.IsModified, true);
    if (!s_Melee.IsLoaded || action == FileAction::Reload)
    {
        LoadDraft(editor, s_Melee, [](EnemyRobotData& data, std::string& error)
        {
            return EnemyRobotDataLoader::LoadCharacter("assets/settings/enemy_robot.json", data, error);
        });
        action = FileAction::None;
    }
    if (!s_Melee.Error.empty())
    {
        ShowLoadError(s_Melee.Error);
        ImGui::PopID();
        return;
    }
    EnemyRobotData& data = s_Melee.Data;
    SaveDraft(editor, s_Melee, action, SaveMelee, "Saved melee robot settings.");
    ImGui::TextWrapped("The melee robot walks toward the player. From a distance it may jump forward and kick. When the player is close enough it stops, charges, and discharges electricity in a sphere around itself.");
    bool isChanged = DrawBody(data);

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used while chasing the player, or walking to the position it last saw or was told by a nearby ally.");
    isChanged |= DrawAction("Idle (waiting)", data.Actions.Idle, kTurn, "Used when it has not noticed the player or is already at the stop distance.");
    if (ImGui::TreeNode("Not chosen by the current AI"))
    {
        ImGui::TextWrapped("The AI never starts these by itself. They only run when code requests them, so changing them has no visible effect now.");
        isChanged |= DrawAction("Run", data.Actions.Run, kStop | kSpeed | kTurn, "A faster approach.");
        isChanged |= DrawAction("WalkBack", data.Actions.WalkBack, kSpeed | kTurn, "Backs away while facing the player.");
        ImGui::TreePop();
    }

    isChanged |= DrawParry(data.Parry);
    isChanged |= DrawJumpKick(data.JumpKick);
    isChanged |= DrawElectricAttack(data.ElectricAttack);
    s_Melee.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyRanged(SceneEditor& editor)
{
    ImGui::PushID("EnemyRanged");
    FileAction action = DrawFileBar("File", "All ranged robots", "assets/settings/enemy_robot_ranged.json", s_Ranged.IsModified, true);
    if (!s_Ranged.IsLoaded || action == FileAction::Reload)
    {
        LoadDraft(editor, s_Ranged, [](RangedData& data, std::string& error)
        {
            return EnemyRobotDataLoader::LoadRangedCharacter(data.Character, data.Shooting, error);
        });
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
    SaveDraft(editor, s_Ranged, action, SaveRanged, "Saved ranged robot settings.");
    ImGui::TextWrapped("The ranged robot keeps its distance and shoots. Too far: it walks closer. Too close: it backs away. In between: it circles the player and, when it is its turn, stops, aims, and fires one bullet pattern, then waits for the cooldown.");
    bool isChanged = DrawBody(data);

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used when the player is farther than the attack range, or walking to the position it last saw or was told by a nearby ally. Its detection range is how far the robot notices the player by itself.");
    isChanged |= DrawAction("WalkBack (retreat)", data.Actions.WalkBack, kSpeed | kTurn, "Used when the player is closer than the retreat distance.");
    isChanged |= DrawAction("Idle (aiming)", data.Actions.Idle, kTurn, "Used inside the attack range while waiting to shoot.");
    isChanged |= DrawAction("Shoot", data.Actions.Shoot, kTurn, "Used during the shooting animation. A slower turn makes the shots easier to sidestep.");
    if (ImGui::TreeNode("Not chosen by the current AI"))
    {
        ImGui::TextWrapped("The AI never starts this by itself, so changing it has no visible effect now.");
        isChanged |= DrawAction("Run", data.Actions.Run, kStop | kSpeed | kTurn, "A faster approach.");
        ImGui::TreePop();
    }

    isChanged |= DrawShooting(editor, shooting);
    s_Ranged.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyFlying(SceneEditor& editor)
{
    ImGui::PushID("EnemyFlying");
    FileAction action = DrawFileBar("File", "All flying robots", EnemyRobotDataLoader::kFlyingCharacterPath, s_Flying.IsModified, true);
    if (!s_Flying.IsLoaded || action == FileAction::Reload)
    {
        LoadDraft(editor, s_Flying, [](RangedData& data, std::string& error)
        {
            return EnemyRobotDataLoader::LoadRangedCharacter(data.Character, data.Shooting, error, true);
        });
        action = FileAction::None;
    }
    if (!s_Flying.Error.empty())
    {
        ShowLoadError(s_Flying.Error);
        ImGui::PopID();
        return;
    }
    EnemyRobotData& data = s_Flying.Data.Character;
    EnemyRobotShootingSettings& shooting = s_Flying.Data.Shooting;
    SaveDraft(editor, s_Flying, action, SaveFlying, "Saved flying robot settings.");
    ImGui::TextWrapped("The flying robot hovers above the ground and shoots from the air. It approaches when the player is beyond the attack range and backs away when the player is too close.");
    bool isChanged = DrawBody(data);

    ImGui::SeparatorText("Hover");
    isChanged |= Float("Hover height", data.HoverHeightAboveGround, 0.05f, 0.0f, 100.0f, "%.2f", "真下の地形から保つ高さ（ワールド単位）。\n区域の Flying enemy height や、物件ごとの指定があればそちらを使う。");
    isChanged |= Float("Hover return speed", data.HoverReturnSpeed, 0.05f, 0.01f, 100.0f, "%.2f", "押されたり打ち上げられたりして高さがずれた時、元の高さへ戻る速さ（ワールド単位/秒）。");
    ImGui::SeparatorText("Body tilt");
    float maxDegrees = DirectX::XMConvertToDegrees(data.Tilt.MaxAngle);
    float moveDegrees = DirectX::XMConvertToDegrees(data.Tilt.MoveAngle);
    if (Float("Max tilt (deg)", maxDegrees, 0.25f, 0.1f, 89.9f, "%.1f", "被弾などで機体が傾く角度の上限。90 未満。"))
    {
        data.Tilt.MaxAngle = DirectX::XMConvertToRadians(maxDegrees);
        data.Tilt.MoveAngle = std::min(data.Tilt.MoveAngle, data.Tilt.MaxAngle);
        isChanged = true;
    }
    if (Float("Tilt while moving (deg)", moveDegrees, 0.25f, 0.1f, maxDegrees, "%.1f", "移動の向きへ機体を倒す角度。Max tilt 以下。"))
    {
        data.Tilt.MoveAngle = DirectX::XMConvertToRadians(moveDegrees);
        isChanged = true;
    }
    isChanged |= Degrees("Tilt speed (deg/sec)", data.Tilt.AngleSpeed, 1.0f, 0.1f, 3600.0f, "傾きが目標の角度へ近づく速さ。");

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used when the player is farther than the attack range, or walking to the position it last saw or was told by a nearby ally. Its detection range is how far the robot notices the player by itself.");
    isChanged |= DrawAction("WalkBack (retreat)", data.Actions.WalkBack, kSpeed | kTurn, "Used when the player is closer than the retreat distance. Speed 0 turns retreating off.");
    isChanged |= DrawAction("Idle (aiming)", data.Actions.Idle, kTurn, "Used inside the attack range while waiting to shoot.");
    isChanged |= DrawAction("Shoot", data.Actions.Shoot, kTurn, "Used during the shooting animation.");

    isChanged |= DrawShooting(editor, shooting);
    s_Flying.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyBoss(SceneEditor& editor)
{
    ImGui::PushID("EnemyBoss");
    FileAction action = DrawFileBar("File", "The boss", EnemyRobotDataLoader::kBossCharacterPath, s_Boss.IsModified, true);
    if (!s_Boss.IsLoaded || action == FileAction::Reload)
    {
        LoadDraft(editor, s_Boss, [](BossData& data, std::string& error)
        {
            return EnemyRobotDataLoader::LoadBossCharacter(data.Character, data.Shooting, data.Boss, error);
        });
        action = FileAction::None;
    }
    if (!s_Boss.Error.empty())
    {
        ShowLoadError(s_Boss.Error);
        ImGui::PopID();
        return;
    }
    EnemyRobotData& data = s_Boss.Data.Character;
    SaveDraft(editor, s_Boss, action, SaveBoss, "Saved boss settings.");
    ImGui::TextWrapped("The boss walks toward the player, discharges electricity when close, and shoots from farther away. It rests between attacks.");
    bool isChanged = DrawBody(data);
    isChanged |= Float("Model scale", data.ModelScale, 0.01f, 0.01f, 20.0f, "%.2f", "見た目の大きさの倍率。当たり判定の大きさは Body radius と Body height で別に決める。");

    ImGui::SeparatorText("Movement");
    isChanged |= DrawAction("Walk (approach)", data.Actions.Walk, kAllFields, "Used whenever the player is inside the detection range.");
    isChanged |= DrawAction("Idle (waiting)", data.Actions.Idle, kTurn, "Used while resting or already at the stop distance.");
    isChanged |= DrawAction("Shoot", data.Actions.Shoot, kTurn, "Used during the shooting animation.");

    ImGui::SeparatorText("Attack interval");
    isChanged |= Float("Rest seconds", s_Boss.Data.Boss.RestSeconds, 0.05f, 0.0f, 60.0f, "%.2f", "一つの技を終えてから次の技を始めるまでの秒数。主役が攻めに転じる隙になる。");

    isChanged |= DrawParry(data.Parry);
    isChanged |= DrawElectricAttack(data.ElectricAttack);
    isChanged |= DrawShooting(editor, s_Boss.Data.Shooting, false);
    s_Boss.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawEnemyAnimations(SceneEditor& editor)
{
    ImGui::PushID("EnemyAnimations");
    FileAction action = DrawFileBar("File", "All robots", "assets/settings/enemy_robot_animations.json", s_Animations.IsModified, true);
    const bool reloadAnimations = !s_Animations.IsLoaded || action == FileAction::Reload;
    if (reloadAnimations)
    {
        LoadDraft(editor, s_Animations, [](EnemyRobotAnimationDefinitionSet& data, std::string& error)
        {
            return EnemyRobotDataLoader::LoadAnimations(data, error);
        });
        action = FileAction::None;
    }
    if (!s_Animations.Error.empty())
    {
        ShowLoadError(s_Animations.Error);
        ImGui::PopID();
        return;
    }
    SaveDraft(editor, s_Animations, action, SaveAnimations, "Saved enemy animations.");

    using namespace ImGui_CharacterEvents;
    EventResourceNames& resources = GetEventResourceNames();
    if (ImGui::Button("Reload event resources") || reloadAnimations)
    {
        LoadEventResourceNames(resources);
    }
    RefreshShotNames(resources);
    if (!resources.Error.empty()) ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "%s", resources.Error.c_str());
    static int s_RobotFilter = 0;
    constexpr const EnemyRobotTraits* filters[] = {
        nullptr, &EnemyRobotMelee::kTraits, &EnemyRobotRanged::kTraits, &EnemyRobotFlying::kTraits, &EnemyRobotBoss::kTraits
    };
    ImGui::Combo("Show events for", &s_RobotFilter, "All robots\0Melee\0Ranged\0Flying\0Boss\0");
    const EnemyRobotTraits* traits = filters[s_RobotFilter];
    ImGui::TextWrapped("Display filter only. Edits affect all robots using the clip. Restart the stage after saving animation events.");
    ImGui::TextWrapped("Which animation clip each robot state plays, and when in the clip its events fire. ElectricDischarge and JumpKick are only for robots that have those attacks.");
    struct Row
    {
        const char* Name; // FindEnemyRobotAnimationState が受け付ける名前。
        EnemyRobotAnimationDefinition EnemyRobotAnimationDefinitionSet::* Member;
        const char* Description;
    };
    constexpr Row rows[] =
    {
        {"Idle", &EnemyRobotAnimationDefinitionSet::Idle, "Standing. Also shown while the melee robot charges."},
        {"Walk", &EnemyRobotAnimationDefinitionSet::Walk, "Approaching the player. Footsteps play on ground robots only."},
        {"WalkBack", &EnemyRobotAnimationDefinitionSet::WalkBack, "Backing away. Footsteps play on ground robots only."},
        {"Run", &EnemyRobotAnimationDefinitionSet::Run, "Not chosen by the current AI."},
        {"Shoot", &EnemyRobotAnimationDefinitionSet::Shoot, "One play fires one wave of the bullet pattern."},
        {"ElectricDischarge", &EnemyRobotAnimationDefinitionSet::ElectricDischarge, "Discharge for melee robots and bosses."},
        {"JumpKick", &EnemyRobotAnimationDefinitionSet::JumpKick, "Melee robot only. Crouch, take off, and kick. The last pose is held until it lands."},
        {"JumpKickLand", &EnemyRobotAnimationDefinitionSet::JumpKickLand, "Melee robot only. Starts when the jump kick touches the ground."},
        {"Damage", &EnemyRobotAnimationDefinitionSet::Damage, "Played when hit. The robot cannot act until it ends."},
        {"Death", &EnemyRobotAnimationDefinitionSet::Death, "Played at zero health. The robot is removed when it ends."},
    };
    bool isChanged = false;
    for (const Row& row : rows)
    {
        if (traits && traits->IsMelee && row.Member == &EnemyRobotAnimationDefinitionSet::Shoot) continue;
        if (traits && !traits->HasAnimation(*FindEnemyRobotAnimationState(row.Name))) continue;
        if (!ImGui::TreeNode(row.Name)) continue;

        EnemyRobotAnimationDefinition& animation = s_Animations.Data.*row.Member;
        ImGui::TextDisabled("%s", row.Description);
        isChanged |= Text("Animation file", animation.AnimationFile, "再生するクリップのファイル名。\nassets/model/samgrady_mech_low_poly/converted/ からの相対。");
        const bool isAlwaysOneShot = row.Member == &EnemyRobotAnimationDefinitionSet::ElectricDischarge ||
            row.Member == &EnemyRobotAnimationDefinitionSet::JumpKick || row.Member == &EnemyRobotAnimationDefinitionSet::JumpKickLand;
        if (!isAlwaysOneShot)
        {
            if (ImGui::Checkbox("Loop", &animation.IsLooping))
            {
                isChanged = true;
                for (AnimationEventMarker& event : animation.Events)
                {
                    if (!animation.IsLooping) event.Repeat = AnimationEventRepeat::Once;
                    else if (event.Name == "Footstep") event.Repeat = AnimationEventRepeat::EachLoop;
                }
            }
            ImGui::SetItemTooltip("終わりまで再生したら先頭へ戻って繰り返す。歩きや待機は ON、一回で終わる動作は OFF。");
        }
        isChanged |= Float("Playback speed", animation.PlaybackSpeed, 0.01f, 0.01f, 10.0f, "%.2f", "再生の倍率。1 が元の速さ。\n一回で終わる動作では、小さいほど動作が長くなり、イベントも遅く起きる。");
        isChanged |= Float("Blend seconds", animation.BlendSeconds, 0.005f, 0.0f, 5.0f, "%.3f", "前の動作からこの動作へ姿勢を混ぜて切り替える秒数。0 は即時に切り替わる。");
        int remove = -1;
        for (std::size_t index = 0; index < animation.Events.size(); ++index)
        {
            AnimationEventMarker& event = animation.Events[index];
            if (traits && traits->IsFlying && event.Name == "Footstep") continue;
            ImGui::PushID(static_cast<int>(index));
            const auto kind = CharacterEvent::GetKind(event.Name);
            const bool isCommon = kind != CharacterEvent::Kind::Invalid;
            if (isCommon)
            {
                ImGui::Separator();
                const char* preview = "";
                for (const auto& option : kCommon)
                {
                    if (kind == option.Kind) preview = option.Label;
                }
                if (ImGui::BeginCombo("Event type", preview))
                {
                    if (SelectCommonType(event.Name, resources))
                    {
                        event.Playback = SoundPlayback::Default;
                        isChanged = true;
                    }
                    ImGui::EndCombo();
                }
                const bool resourceChanged = DrawCommonResource(event.Name, resources);
                isChanged |= resourceChanged;
                const bool loopingSound = IsLoopingSound(event.Name, resources);
                if (loopingSound && (resourceChanged || kind != CharacterEvent::Kind::Sound))
                {
                    event.Repeat = AnimationEventRepeat::Once;
                    if (event.Playback == SoundPlayback::OneShot) event.Playback = SoundPlayback::Default;
                }
                if (CharacterEvent::GetKind(event.Name) == CharacterEvent::Kind::Sound)
                {
                    isChanged |= DrawSoundPlayback(event.Playback, loopingSound, SoundPlayback::UntilAnimationEnd);
                }
                if (animation.IsLooping)
                {
                    ImGui::BeginDisabled(loopingSound && event.Repeat == AnimationEventRepeat::Once);
                    bool repeat = event.Repeat == AnimationEventRepeat::EachLoop;
                    if (ImGui::Checkbox("Each loop", &repeat))
                    {
                        event.Repeat = repeat ? AnimationEventRepeat::EachLoop : AnimationEventRepeat::Once;
                        isChanged = true;
                    }
                    ImGui::EndDisabled();
                }
            }
            float ratio = static_cast<float>(event.ClipRatio);
            const std::string label = isCommon ? "Clip ratio" : "Event: " + event.Name + " (clip ratio)";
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
            else if (event.Name == "Takeoff")
            {
                tip = "足が地面を離れて前へ跳ぶ瞬間。ここまでが溜めになる。KickStart より前に置く。";
            }
            else if (event.Name == "KickStart")
            {
                tip = "足先の当たり判定が出る瞬間。足が伸び切る少し前に合わせる。";
            }
            else if (event.Name == "KickEnd")
            {
                tip = "足先の当たり判定が消える瞬間。先に着地した時はそこで消える。";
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
            if (isCommon && ImGui::SmallButton("Remove event")) remove = static_cast<int>(index);
            ImGui::PopID();
        }
        if (remove >= 0)
        {
            animation.Events.erase(animation.Events.begin() + remove);
            isChanged = true;
        }
        // 動作の終了や発射を決める既存の通知は置き換えず、演出だけを追加する。
        if (ImGui::BeginCombo("Add event", "Select event type"))
        {
            AnimationEventMarker added;
            if (SelectCommonType(added.Name, resources))
            {
                animation.Events.push_back(std::move(added));
                isChanged = true;
            }
            ImGui::EndCombo();
        }
        ImGui::TreePop();
    }
    s_Animations.IsModified |= isChanged;
    ImGui::PopID();
}

void ImGui_CombatSettings::DrawBullets(SceneEditor& editor)
{
    ImGui::PushID("Bullets");
    FileAction action = DrawFileBar("File", "All enemy bullets", "assets/settings/bullet_patterns.json + bullet_styles.json", s_Bullets.IsModified, false);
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
        SaveBullets(error);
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
    const ImGui_NamedList::Rules patternRules{
        .NewName = "NewPattern",
        .FindUsers = [](const std::string& name) { return FindPatternUsers(s_PatternRenames.GetSavedName(name)); },
        .Renames = &s_PatternRenames,
    };
    const NamedList::Change patternChange = ImGui_NamedList::DrawButtons(s_PatternList, patternRules, data.Patterns, s_SelectedPattern);
    isChanged |= NamedList::ApplyChange(patternChange, data.Patterns, data.NewPattern, s_SelectedPattern, &s_PatternRenames);
    if (BulletPatternSettings* selected = ImGui_NamedList::DrawList(s_PatternList, patternRules, data.Patterns, s_SelectedPattern))
    {
        ImGui::PushID("Pattern");
        BulletPatternSettings& pattern = *selected;
        isChanged |= Int("Bullets per wave", pattern.Count, 1, 512, "一つの銃口が一波で同時に撃つ弾の数。王は両腕から撃つので、この 2 倍の弾が出る。");
        int shape = static_cast<int>(pattern.Shape);
        const bool isShapeChanged = ImGui::Combo("Shape", &shape, "Fan\0Cone\0");
        ImGui::SetItemTooltip("一波の弾の広げ方。\nFan: 水平に等間隔で並べる扇。\nCone: 円錐の中へ一発ずつ無作為に散らす。間隔を短くすると掃射になる。");
        if (isShapeChanged)
        {
            pattern.Shape = static_cast<BulletPatternShape>(shape);
            isChanged = true;
        }
        isChanged |= Float("Spread (deg)", pattern.SpreadDegrees, 0.5f, 0.0f, 180.0f, "%.1f", "弾を広げる角度の幅。狙う方向が中央。\nFan は左右の端から端までの角度で、弾数が 1 の時は使わない。Cone は円錐の頂点の角度。\n0 なら全弾が同じ方向へ飛ぶ。");
        isChanged |= Int("Waves", pattern.Waves, 1, 64, "一回の攻撃で撃つ波の数。途中で動作が中断されると残りの波は撃たない。\nInterval が 0 なら一波ごとに射撃アニメーションを一回再生する。0 より大きければ、波の数 × 間隔が撃ち続ける秒数になる。");
        int aim = static_cast<int>(pattern.Aim);
        const bool isAimChanged = ImGui::Combo("Aim", &aim, "Each wave\0Keep first wave direction\0");
        ImGui::SetItemTooltip("二波目以降の向き。\nEach wave: 毎波、標的へ向き直してから撃つ（追いかける弾幕）。\nKeep first wave direction: 一波目の向きを最後まで使う（動けば避けられる弾幕）。");
        if (isAimChanged)
        {
            pattern.Aim = static_cast<BulletPatternAim>(aim);
            isChanged = true;
        }
        const bool isMinChanged = Float("Interval min (sec)", pattern.IntervalMinSeconds, 0.01f, 0.0f, 60.0f, "%.2f", "波の間隔の下限。0 より大きいと、射撃動作の通知ではなくこの時間で撃つ。0 は通知で撃つ。");
        const bool isMaxChanged = Float("Interval max (sec)", pattern.IntervalMaxSeconds, 0.01f, 0.0f, 60.0f, "%.2f", "波の間隔の上限。下限との間で毎回選ぶ。");
        // 保存できない組み合わせを作らないよう、動かした側にもう片方を合わせる。
        if (isMinChanged && (pattern.IntervalMinSeconds <= 0.0f || pattern.IntervalMaxSeconds < pattern.IntervalMinSeconds))
        {
            pattern.IntervalMaxSeconds = pattern.IntervalMinSeconds;
        }
        if (isMaxChanged && (pattern.IntervalMinSeconds <= 0.0f || pattern.IntervalMinSeconds > pattern.IntervalMaxSeconds))
        {
            pattern.IntervalMinSeconds = pattern.IntervalMaxSeconds;
        }
        isChanged |= isMinChanged || isMaxChanged;
        isChanged |= Float("Bullet speed", pattern.BulletSpeed, 0.05f, 0.01f, 200.0f, "%.2f", "弾の速さ（ワールド単位/秒）。弾はまっすぐ飛ぶ。");
        isChanged |= Float("Bullet lifetime (sec)", pattern.BulletLifetimeSeconds, 0.05f, 0.01f, 600.0f, "%.2f", "撃ってから消えるまでの秒数。速さ × 秒数が届く距離になる。");
        ImGui::TextDisabled("Reach: %.1f world units", pattern.BulletSpeed * pattern.BulletLifetimeSeconds);
        isChanged |= Float("Bullet radius", pattern.BulletRadius, 0.005f, 0.005f, 50.0f, "%.3f", "弾の半径（ワールド単位）。見た目の大きさと当たり判定の両方に使う。");
        isChanged |= SelectName("Bullet style", pattern.BulletStyle, GetNames(data.Styles), nullptr, "この弾の外見。下の Styles で編集する。");
        isChanged |= Float("Style intensity", pattern.BulletIntensity, 0.01f, 0.0f, 100.0f, "%.2f", "外見の色に掛ける倍率。1 が Styles の色そのまま。大きくすると Bloom で強く光る。");
        ImGui::PopID();
    }

    ImGui::SeparatorText("Styles");
    const ImGui_NamedList::Rules styleRules{
        .NewName = "NewStyle",
        .FindUsers = FindStyleUsers,
        .Renames = &s_StyleRenames,
    };
    const NamedList::Change styleChange = ImGui_NamedList::DrawButtons(s_StyleList, styleRules, data.Styles, s_SelectedStyle);
    isChanged |= NamedList::ApplyChange(styleChange, data.Styles, data.NewStyle, s_SelectedStyle, &s_StyleRenames);
    ApplyStyleChange(data, styleChange);
    if (BulletStyleSettings* selected = ImGui_NamedList::DrawList(s_StyleList, styleRules, data.Styles, s_SelectedStyle))
    {
        ImGui::PushID("Style");
        BulletStyleSettings& style = *selected;
        if (ImGui::Checkbox("3D sphere mesh", &style.IsSphereModel))
        {
            if (style.IsSphereModel)
            {
                style.BlendMode = BulletBlendMode::Opaque;
            }
            isChanged = true;
        }
        if (style.IsSphereModel)
        {
            isChanged |= HdrColor("Diffuse color", style.CoreColor, "球モデルの拡散色。");
            isChanged |= HdrColor("Emission color", style.RimColor, "球モデルの発光色。");
        }
        else
        {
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
        }
        isChanged |= SelectName("Hit effect", style.HitEffect, ImGui_CharacterEvents::GetEventResourceNames().Effects, "(none)", "キャラクターや地形に当たった時に出す粒子。particles.json のエフェクト名。");
        ImGui::PopID();
    }
    s_Bullets.IsModified |= isChanged;
    ImGui::PopID();
}

bool ImGui_CombatSettings::IsEnemyMeleeModified() { return s_Melee.IsModified; }
bool ImGui_CombatSettings::IsEnemyRangedModified() { return s_Ranged.IsModified; }
bool ImGui_CombatSettings::IsEnemyFlyingModified() { return s_Flying.IsModified; }
bool ImGui_CombatSettings::IsEnemyBossModified() { return s_Boss.IsModified; }
bool ImGui_CombatSettings::IsEnemyAnimationsModified() { return s_Animations.IsModified; }
bool ImGui_CombatSettings::IsBulletsModified() { return s_Bullets.IsModified; }

void ImGui_CombatSettings::VisitAnimationEventNames(const std::function<void(std::string& name)>& visit)
{
    using Set = EnemyRobotAnimationDefinitionSet;
    for (const auto member : {&Set::Idle, &Set::Walk, &Set::WalkBack, &Set::Run, &Set::Shoot, &Set::ElectricDischarge,
        &Set::JumpKick, &Set::JumpKickLand, &Set::Damage, &Set::Death})
    {
        for (AnimationEventMarker& event : (s_Animations.Data.*member).Events) visit(event.Name);
    }
}

void ImGui_CombatSettings::VisitEffectNames(const std::function<void(std::string& effectName)>& visit)
{
    VisitAnimationEventNames([&visit](std::string& name) { CharacterEvent::VisitEffectName(name, visit); });
    for (auto& [name, style] : s_Bullets.Data.Styles)
    {
        visit(style.HitEffect);
    }
    visit(s_Bullets.Data.NewStyle.HitEffect);
}

void ImGui_CombatSettings::AddUnsaved(std::vector<ImGui_GameSettings::UnsavedItem>& items)
{
    if (s_Melee.IsModified) items.push_back(MakeUnsaved("Melee robot", s_Melee, SaveMelee));
    if (s_Ranged.IsModified) items.push_back(MakeUnsaved("Ranged robot", s_Ranged, SaveRanged));
    if (s_Flying.IsModified) items.push_back(MakeUnsaved("Flying robot", s_Flying, SaveFlying));
    if (s_Boss.IsModified) items.push_back(MakeUnsaved("Boss", s_Boss, SaveBoss));
    if (s_Animations.IsModified) items.push_back(MakeUnsaved("Enemy animations", s_Animations, SaveAnimations));
    // 弾の保存は成功時に自分で未保存の印を消す。
    if (s_Bullets.IsModified) items.push_back({"Bullets", SaveBullets});
}
